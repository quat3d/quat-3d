// scatter_system (ROADMAP R9.2, R9.5): regenerates the InstancedMesh of
// every Scatter / ScatterBrush entity whose inputs changed. Gathers what the
// pure domain functions (scatter_domains.hpp) need from the registry — the
// splines a curve domain or mask reads, the surface mesh — and keys each
// generation on all of it. See include/engine/scene/scatter.hpp.

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/core/profile.hpp"
#include "engine/scene/primitives.hpp"
#include "engine/scene/scatter.hpp"
#include "engine/scene/scatter_edit.hpp"
#include "engine/scene/scene_changes.hpp"
#include "engine/scene/spline.hpp"
#include "scatter_hash.hpp"

namespace engine::scene {

namespace {

constexpr std::string_view k_primitive_prefix = "primitive:";

[[nodiscard]] glm::mat4 world_of(const entt::registry& r, entt::entity e) {
    const auto* t = r.try_get<Transform>(e);
    return t != nullptr ? t->world : glm::mat4(1.0F);
}

void hash_mat4(Fnv64& h, const glm::mat4& m) {
    for (int c = 0; c < 4; ++c) {
        for (int k = 0; k < 4; ++k) h.f32(m[c][k]);
    }
}

// The spline entities a reference names, in entity order.
[[nodiscard]] std::vector<entt::entity> referenced_splines(const entt::registry& r, entt::entity self,
                                                           const ScatterCurveRef& ref) {
    std::vector<entt::entity> out;
    if (ref.network == 0 && ref.spline == 0) {
        if (r.all_of<Spline>(self)) out.push_back(self);
        return out;
    }
    for (const entt::entity e : r.view<const Spline>()) {
        const Spline& s = r.get<const Spline>(e);
        if (ref.network != 0 && s.network != ref.network) continue;
        if (ref.spline != 0 && s.id != ref.spline) continue;
        out.push_back(e);
    }
    std::sort(out.begin(), out.end(),
              [](entt::entity a, entt::entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    return out;
}

// Grows `rect` by the XZ footprint of the referenced splines (control
// points, padded by their widths and `pad`: Catmull-Rom stays near them).
void grow_by_splines(const entt::registry& r, const std::vector<entt::entity>& es, float pad, bool& any,
                     ScatterRect& rect) {
    for (const entt::entity e : es) {
        if (const auto* c = r.try_get<SplineCache>(e); c != nullptr && c->valid) {
            const glm::vec2 lo(c->bounds.min.x - pad, c->bounds.min.z - pad);
            const glm::vec2 hi(c->bounds.max.x + pad, c->bounds.max.z + pad);
            rect = any ? ScatterRect{glm::min(rect.min, lo), glm::max(rect.max, hi)} : ScatterRect{lo, hi};
            any = true;
            continue;
        }
        const Spline& s = r.get<const Spline>(e);
        const glm::mat4 m = world_of(r, e);
        for (const SplinePoint& p : s.points) {
            const glm::vec3 w(m * glm::vec4(p.position, 1.0F));
            const float g = pad + p.width;
            const glm::vec2 lo(w.x - g, w.z - g);
            const glm::vec2 hi(w.x + g, w.z + g);
            rect = any ? ScatterRect{glm::min(rect.min, lo), glm::max(rect.max, hi)} : ScatterRect{lo, hi};
            any = true;
        }
    }
}

void hash_splines(Fnv64& h, const entt::registry& r, const std::vector<entt::entity>& es) {
    h.u64(es.size());
    for (const entt::entity e : es) {
        h.u64(spline::content_hash(r.get<const Spline>(e)));
        hash_mat4(h, world_of(r, e));
    }
}

[[nodiscard]] std::shared_ptr<const SurfaceMesh> resolve_surface(const ScatterSurface& s,
                                                                  const ScatterSources& sources) {
    if (s.mesh.starts_with(k_primitive_prefix)) return primitive_surface(s.mesh);
    return sources.mesh ? sources.mesh(s.mesh) : nullptr;
}

// Everything one entity's generation reads.
struct Inputs {
    const Scatter*      scatter = nullptr;
    const ScatterBrush* brush = nullptr;
    const ScatterMasks* masks = nullptr;
    glm::mat4           world{1.0F};
    std::vector<entt::entity> curve_splines;
    std::vector<std::vector<entt::entity>> mask_splines;
    std::shared_ptr<const SurfaceMesh> surface;
    ScatterRect         region{};
    bool                has_region = false;
};

[[nodiscard]] Inputs gather(const entt::registry& r, entt::entity e, const ScatterSources& sources) {
    Inputs in;
    in.scatter = r.try_get<Scatter>(e);
    in.brush = r.try_get<ScatterBrush>(e);
    in.masks = r.try_get<ScatterMasks>(e);
    in.world = r.get<const Transform>(e).world;
    const glm::vec3 centre(in.world[3]);
    const auto grow = [&](glm::vec2 lo, glm::vec2 hi) {
        in.region = in.has_region ? ScatterRect{glm::min(in.region.min, lo), glm::max(in.region.max, hi)}
                                  : ScatterRect{lo, hi};
        in.has_region = true;
    };
    if (in.scatter != nullptr) {
        switch (in.scatter->area) {
        case ScatterArea::rect:
        case ScatterArea::circle: {
            const ScatterRect rc = scatter_rect(*in.scatter, centre);
            grow(rc.min, rc.max);
            break;
        }
        case ScatterArea::curve: {
            in.curve_splines = referenced_splines(r, e, in.scatter->curve.source);
            // How far placements reach from the curve: the widest band, with
            // relative bands in half widths of the widest point.
            float half_width = 0.0F;
            for (const entt::entity se : in.curve_splines) {
                for (const SplinePoint& p : r.get<const Spline>(se).points) half_width = std::max(half_width, p.width);
            }
            half_width = std::min(half_width, spline::k_max_width) * 0.5F;
            float across = 0.0F;
            for (const ScatterBand& b : in.scatter->curve.bands) {
                const float m = std::max(std::abs(b.across.x), std::abs(b.across.y));
                across = std::max(across, b.relative ? m * half_width : m);
            }
            grow_by_splines(r, in.curve_splines, std::min(across, 1.0e4F) + 2.0F, in.has_region, in.region);
            break;
        }
        case ScatterArea::surface: {
            in.surface = resolve_surface(in.scatter->surface, sources);
            if (in.surface) {
                for (const glm::vec3& p : in.surface->positions) {
                    const glm::vec3 w(in.world * glm::vec4(p, 1.0F));
                    grow({w.x, w.z}, {w.x, w.z});
                }
            }
            break;
        }
        }
    }
    if (in.brush != nullptr) {
        for (const ScatterStroke& s : in.brush->strokes) {
            const glm::vec2 c(centre.x + s.centre.x, centre.z + s.centre.y);
            const float rad = std::min(std::max(s.radius, 0.0F), k_scatter_max_stroke_radius);
            grow(c - glm::vec2(rad), c + glm::vec2(rad));
        }
    }
    if (in.masks != nullptr) {
        for (const ScatterMask& m : in.masks->masks) {
            in.mask_splines.push_back(m.kind == ScatterMaskKind::curve ? referenced_splines(r, e, m.curve)
                                                                       : std::vector<entt::entity>{});
        }
    }
    return in;
}

[[nodiscard]] std::uint64_t inputs_key(const entt::registry& r, const Inputs& in, const ScatterGround& ground) {
    Fnv64 h;
    if (in.scatter != nullptr) {
        h.u64(scatter_key(*in.scatter, in.world, 0));
        hash_splines(h, r, in.curve_splines);
        h.u64(in.surface ? in.surface->revision : 0);
    }
    if (in.brush != nullptr) {
        const ScatterBrush& b = *in.brush;
        h.u64(b.strokes.size());
        for (const ScatterStroke& s : b.strokes) hash_scatter_stroke(h, s);
        h.f32(b.min_spacing);
        hash_vec2(h, b.scale_range);
        h.u32(b.random_yaw ? 1U : 0U);
        h.f32(b.align_to_normal);
        h.f32(b.base_offset);
        h.f32(b.mirror);
        hash_vec2(h, b.slope_deg);
        hash_vec2(h, b.height_m);
        h.u32(b.max_instances);
        hash_mat4(h, in.world);
    }
    if (in.masks != nullptr) {
        h.u64(in.masks->masks.size());
        for (std::size_t i = 0; i < in.masks->masks.size(); ++i) {
            hash_scatter_mask(h, in.masks->masks[i]);
            hash_splines(h, r, in.mask_splines[i]);
        }
    }
    if (ground.revision && in.has_region) h.u64(ground.revision(in.region.min, in.region.max));
    return h.nonzero();
}

// The compiled world curves of `es` (invalid splines are skipped and named
// in `warning`).
[[nodiscard]] std::vector<spline::Curve> build_curves(const entt::registry& r, const std::vector<entt::entity>& es,
                                                      std::string& warning) {
    std::vector<spline::Curve> out;
    out.reserve(es.size());
    for (const entt::entity e : es) {
        auto c = spline::Curve::build(world_spline(r, e));
        if (!c) {
            warning = "entity " + std::to_string(entt::to_integral(e)) + ": spline is invalid: " + c.error().message;
            continue;
        }
        out.push_back(std::move(*c));
    }
    return out;
}

[[nodiscard]] ScatterStyle style_of(const Scatter& s) {
    return {s.scale_range, s.random_yaw, s.align_to_normal, s.base_offset, s.mirror, s.slope_deg, s.height_m};
}

[[nodiscard]] ScatterStyle style_of(const ScatterBrush& b) {
    return {b.scale_range, b.random_yaw, b.align_to_normal, b.base_offset, b.mirror, b.slope_deg, b.height_m};
}

// The curve domain's placements; ranges are whole splines, or the edges of a
// curve network.
[[nodiscard]] std::vector<ScatterPlacement> curve_domain(const entt::registry& r, entt::entity self, const Scatter& s,
                                                         const Inputs& in, const ScatterGround& ground,
                                                         const ScatterMaskSet& masks, std::size_t limit,
                                                         std::string& warning) {
    const ScatterCurveRef& ref = s.curve.source;
    if (in.curve_splines.empty()) {
        warning = ref.network == 0 && ref.spline == 0
                      ? std::string("curve: the entity has no spline (set curve.network / curve.spline, or add one)")
                      : "curve: no spline matches network " + std::to_string(ref.network) + ", spline " +
                            std::to_string(ref.spline);
        return {};
    }
    std::vector<ScatterCurveRange> ranges;
    if (ref.network != 0) {
        auto net = build_curve_network(r, ref.network);
        if (!net) {
            warning = "curve: " + net.error().message;
            return {};
        }
        for (const spline::NetworkEdge& edge : net->network.edges) {
            const entt::entity owner = net->entities[edge.curve_index];
            const Spline& sp = r.get<const Spline>(owner);
            if (ref.spline != 0 && sp.id != ref.spline) continue;
            ranges.push_back({&net->curves[edge.curve_index], edge.t0, edge.t1, edge.id, edge.node_a, edge.node_b,
                              sp.follow_ground});
        }
        return curve_placements(s.curve, ranges, style_of(s), s.seed, ground, masks, limit);
    }
    std::vector<spline::Curve> curves;
    curves.reserve(in.curve_splines.size()); // ranges point into it: no reallocation
    for (const entt::entity e : in.curve_splines) {
        auto c = spline::Curve::build(world_spline(r, e));
        if (!c) {
            warning = "entity " + std::to_string(entt::to_integral(e)) + ": spline is invalid: " + c.error().message;
            continue;
        }
        const Spline& sp = r.get<const Spline>(e);
        const std::uint64_t key = sp.id != 0 ? sp.id : (e == self ? 0U : entt::to_integral(e));
        curves.push_back(std::move(*c));
        ranges.push_back({&curves.back(), 0.0F, curves.back().max_param(), key, k_no_node, k_no_node,
                          sp.follow_ground});
    }
    return curve_placements(s.curve, ranges, style_of(s), s.seed, ground, masks, limit);
}

} // namespace

std::shared_ptr<const SurfaceMesh> primitive_surface(std::string_view id) {
    if (!id.starts_with(k_primitive_prefix)) return nullptr;
    const std::string_view name = id.substr(k_primitive_prefix.size());
    static constexpr std::pair<std::string_view, PrimitiveShape> k_shapes[] = {
        {"cube", PrimitiveShape::cube},         {"sphere", PrimitiveShape::sphere},
        {"plane", PrimitiveShape::plane},       {"cylinder", PrimitiveShape::cylinder},
        {"cone", PrimitiveShape::cone},         {"capsule", PrimitiveShape::capsule},
    };
    // Built once per shape (the unit meshes never change); main thread only,
    // like every system.
    static std::shared_ptr<const SurfaceMesh> cache[std::size(k_shapes)];
    for (std::size_t i = 0; i < std::size(k_shapes); ++i) {
        if (k_shapes[i].first != name) continue;
        if (!cache[i]) {
            const MeshData data = make_primitive_data(k_shapes[i].second);
            auto out = std::make_shared<SurfaceMesh>();
            out->positions.reserve(data.vertices.size());
            for (const auto& v : data.vertices) out->positions.push_back(v.position);
            out->indices = data.indices;
            Fnv64 h;
            h.str(id);
            out->revision = h.nonzero();
            cache[i] = std::move(out);
        }
        return cache[i];
    }
    return nullptr;
}

std::uint32_t next_stroke_seed(const ScatterBrush& brush) {
    Fnv64 h;
    h.u64(brush.strokes.size());
    h.u32(brush.strokes.empty() ? 0U : brush.strokes.back().seed);
    const auto seed = static_cast<std::uint32_t>(h.value() ^ (h.value() >> 32U));
    return seed == 0 ? 1U : seed;
}

std::expected<std::uint32_t, core::Error> append_stroke(entt::registry& registry, entt::entity e,
                                                        glm::vec2 centre_world, ScatterStroke stroke, bool has_seed) {
    auto& brush = registry.get_or_emplace<ScatterBrush>(e);
    if (brush.strokes.size() >= k_scatter_max_strokes) {
        return std::unexpected(core::Error{"the brush already holds " + std::to_string(k_scatter_max_strokes) +
                                           " strokes (bake or clear it)"});
    }
    if (!has_seed) stroke.seed = next_stroke_seed(brush);
    const glm::vec3 origin(world_of(registry, e)[3]);
    stroke.centre = centre_world - glm::vec2(origin.x, origin.z);
    brush.strokes.push_back(stroke);
    // A request edit bypassing the codec: report it to the change log (A11.2).
    mark_component_changed(registry, e, "scatter_brush");
    return stroke.seed;
}

std::expected<std::size_t, core::Error> undo_brush_strokes(entt::registry& registry, entt::entity e,
                                                           std::size_t count) {
    auto* brush = registry.try_get<ScatterBrush>(e);
    if (brush == nullptr) return std::unexpected(core::Error{"has no scatter_brush (paint one: scatter.stroke)"});
    const std::size_t removed = undo_strokes(*brush, count);
    if (removed > 0) mark_component_changed(registry, e, "scatter_brush");
    return removed;
}

std::size_t undo_strokes(ScatterBrush& brush, std::size_t count) {
    const std::size_t removed = std::min(count, brush.strokes.size());
    brush.strokes.resize(brush.strokes.size() - removed);
    return removed;
}

std::size_t scatter_system(entt::registry& registry, const ScatterGround& ground, const ScatterSources& sources) {
    QUAT_ZONE_C("scatter_system", core::ProfileCategory::system);
    std::vector<entt::entity> entities;
    for (const entt::entity e : registry.view<Scatter, const Transform>()) entities.push_back(e);
    for (const entt::entity e : registry.view<ScatterBrush, const Transform>(entt::exclude<Scatter>)) {
        entities.push_back(e);
    }
    std::size_t regenerated = 0;
    for (const entt::entity e : entities) {
        const Inputs in = gather(registry, e, sources);
        const std::uint64_t key = inputs_key(registry, in, ground);
        const std::uint64_t previous = in.scatter != nullptr ? in.scatter->generated : in.brush->generated;
        if (key == previous) continue;

        std::string warning;
        ScatterMaskSet masks;
        if (in.masks != nullptr) {
            const std::size_t n = std::min(in.masks->masks.size(), k_scatter_max_masks);
            for (std::size_t i = 0; i < n; ++i) {
                const ScatterMask& m = in.masks->masks[i];
                ScatterMaskSet::Entry entry{.mask = &m, .curves = {}};
                if (m.kind == ScatterMaskKind::curve) entry.curves = build_curves(registry, in.mask_splines[i], warning);
                masks.entries.push_back(std::move(entry));
            }
        }

        std::vector<ScatterPlacement> placements;
        if (in.scatter != nullptr) {
            const Scatter& s = *in.scatter;
            const std::size_t limit = std::min(s.max_instances, k_scatter_instance_limit);
            switch (s.area) {
            case ScatterArea::rect:
            case ScatterArea::circle: placements = scatter_area_placements(s, in.world, ground, masks); break;
            case ScatterArea::curve:
                placements = curve_domain(registry, e, s, in, ground, masks, limit, warning);
                break;
            case ScatterArea::surface:
                if (!in.surface) {
                    warning = "surface: unknown mesh '" + s.surface.mesh +
                              "' (\"primitive:<shape>\" or a dynamic mesh id)";
                } else {
                    placements = surface_placements(s.surface, *in.surface, in.world, style_of(s), s.seed, ground,
                                                    masks, limit);
                }
                break;
            }
        }
        const std::size_t base = placements.size();
        if (in.brush != nullptr) {
            const ScatterBrush& b = *in.brush;
            const std::size_t limit = std::min(b.max_instances, k_scatter_instance_limit);
            const ScatterStyle style = style_of(b);
            const glm::vec3 origin(in.world[3]);
            const std::size_t n = std::min(b.strokes.size(), k_scatter_max_strokes);
            for (std::size_t i = 0; i < n; ++i) {
                apply_stroke(placements, b.strokes[i], style, b.min_spacing, origin, ground, masks,
                             std::max(limit, base));
            }
        }

        const std::size_t brushed = placements.size();
        registry.get_or_emplace<InstancedMesh>(e).instances = to_instances(placements, in.world);
        registry.emplace_or_replace<ScatterStatus>(e, ScatterStatus{std::move(warning), base, brushed});
        if (auto* s = registry.try_get<Scatter>(e)) {
            s->generated = key;
            ++s->generation;
        }
        if (auto* b = registry.try_get<ScatterBrush>(e)) {
            b->generated = key;
            ++b->generation;
        }
        ++regenerated;
    }
    return regenerated;
}

} // namespace engine::scene
