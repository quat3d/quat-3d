#include "engine/terrain/cdlod.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

namespace engine::terrain {

namespace {

// Box in eye-relative metres.
struct Box {
    glm::vec3 lo{0.0F};
    glm::vec3 hi{0.0F};
};

[[nodiscard]] float box_distance(const Box& b) {
    // The eye is the origin: per axis, how far the box lies off it.
    const glm::vec3 d = glm::max(glm::max(b.lo, -b.hi), glm::vec3(0.0F));
    return glm::length(d);
}

[[nodiscard]] bool box_in_frustum(const std::array<glm::vec4, 6>& planes, const Box& b) {
    for (const glm::vec4& p : planes) {
        const glm::vec3 v(p.x >= 0.0F ? b.hi.x : b.lo.x, p.y >= 0.0F ? b.hi.y : b.lo.y,
                          p.z >= 0.0F ? b.hi.z : b.lo.z);
        if (glm::dot(glm::vec3(p), v) + p.w < 0.0F) return false;
    }
    return true;
}

class Selector {
public:
    Selector(const CdlodLevels& levels, const CdlodView& view, const HeightComposite& heights)
        : levels_(levels), view_(view), heights_(heights) {}

    // The box of the lattice square [corner, corner + size]; false when no
    // height data covers it.
    [[nodiscard]] bool box(glm::ivec2 corner, std::int32_t size, Box& out) const {
        const glm::vec2 lo(static_cast<float>(corner.x), static_cast<float>(corner.y));
        const glm::vec2 hi = lo + static_cast<float>(size);
        const glm::vec2 mm = heights_.bounds(lo, hi);
        if (mm.x > mm.y) return false;
        const float q = levels_.quad_m;
        out.lo = glm::vec3((lo.x - view_.eye_lattice.x) * q, mm.x - view_.eye_height,
                           (lo.y - view_.eye_lattice.y) * q);
        out.hi = glm::vec3((hi.x - view_.eye_lattice.x) * q, mm.y - view_.eye_height,
                           (hi.y - view_.eye_lattice.y) * q);
        if (view_.planet_radius_m > 0.0F) {
            // The drop grows with horizontal distance: the farthest corner
            // lowers the bottom, the nearest point the top.
            const glm::vec2 nearest = glm::max(glm::max(glm::vec2(out.lo.x, out.lo.z),
                                                        -glm::vec2(out.hi.x, out.hi.z)),
                                               glm::vec2(0.0F));
            const glm::vec2 farthest = glm::max(glm::abs(glm::vec2(out.lo.x, out.lo.z)),
                                                glm::abs(glm::vec2(out.hi.x, out.hi.z)));
            out.lo.y -= cdlod_curvature_drop(glm::length(farthest), view_.planet_radius_m);
            out.hi.y -= cdlod_curvature_drop(glm::length(nearest), view_.planet_radius_m);
        }
        return true;
    }

    void emit(glm::ivec2 corner, std::uint32_t level, std::vector<CdlodPatch>& out) const {
        const std::int32_t size = static_cast<std::int32_t>(cdlod_patch_quads) << level;
        Box b;
        if (!box(corner, size, b)) return;
        if (!box_in_frustum(view_.planes, b)) return;
        if (levels_.far_field && box_distance(b) > levels_.view_distance_m) return;
        CdlodPatch p;
        p.corner = corner;
        p.level = level;
        p.near = level <= levels_.tile_level &&
                 heights_.tile_loaded(heights_.tile_of(glm::vec2(corner) + 0.5F));
        out.push_back(p);
    }

    void emit_whole(const CdlodNode& n, std::vector<CdlodPatch>& out) const {
        const std::int32_t half = levels_.node_quads(n.level) / 2;
        for (std::int32_t j = 0; j < 2; ++j) {
            for (std::int32_t i = 0; i < 2; ++i) {
                emit(n.corner + glm::ivec2(i * half, j * half), n.level, out);
            }
        }
    }

    [[nodiscard]] std::vector<CdlodPatch> run(std::span<const CdlodNode> roots) const {
        std::vector<CdlodPatch> out;
        std::vector<CdlodNode> current(roots.begin(), roots.end());
        std::vector<CdlodNode> next;
        bool at_roots = true;
        while (!current.empty()) {
            next.clear();
            for (const CdlodNode& n : current) {
                Box b;
                if (!box(n.corner, levels_.node_quads(n.level), b)) continue;
                if (!box_in_frustum(view_.planes, b)) continue; // the whole subtree
                const float d = box_distance(b);
                if (levels_.far_field && d > levels_.view_distance_m) continue;
                if (d > levels_.range[n.level]) {
                    // Only roots get here: beyond the top range nothing is
                    // drawn with a far field; a bounded (tile) world still
                    // draws its roots at their own level.
                    if (at_roots && !levels_.far_field) emit_whole(n, out);
                    continue;
                }
                if (n.level == 0 || d > levels_.range[n.level - 1]) {
                    emit_whole(n, out);
                    continue;
                }
                const std::int32_t half = levels_.node_quads(n.level) / 2;
                for (std::int32_t j = 0; j < 2; ++j) {
                    for (std::int32_t i = 0; i < 2; ++i) {
                        const CdlodNode child{n.corner + glm::ivec2(i * half, j * half),
                                              n.level - 1};
                        Box cb;
                        if (!box(child.corner, half, cb)) continue;
                        if (box_distance(cb) <= levels_.range[child.level]) {
                            next.push_back(child);
                        } else {
                            emit(child.corner, n.level, out); // the parent's quadrant
                        }
                    }
                }
            }
            std::swap(current, next);
            at_roots = false;
        }
        std::ranges::sort(out, {}, [](const CdlodPatch& p) {
            return std::tuple(p.level, p.corner.y, p.corner.x);
        });
        return out;
    }

private:
    const CdlodLevels&     levels_;
    const CdlodView&       view_;
    const HeightComposite& heights_;
};

} // namespace

float cdlod_min_distance_ratio(float morph_start) {
    // diag(node) <= morph_start * range(level): sqrt(2 s² + s²) = sqrt(3) s.
    return std::sqrt(3.0F) / std::clamp(morph_start, 0.05F, 0.95F);
}

CdlodLevels cdlod_levels(const CdlodConfig& config) {
    CdlodLevels out;
    const std::uint32_t spans = std::max(config.tile_resolution, 2U) - 1;
    // Tiles are level-T nodes: 32 * 2^T leaf quads, as close as possible to
    // one quad per texel (exactly one when spans = 32 * 2^T, the usual 2^n + 1).
    std::uint32_t t = 0;
    while (t + 1 < cdlod_max_levels && (cdlod_node_quads << (t + 1)) <= spans) ++t;
    out.tile_level = t;
    out.quads_per_tile = static_cast<std::int32_t>(cdlod_node_quads << t);
    const float tile_m = std::max(config.tile_size_m, 1.0F);
    out.quad_m = tile_m / static_cast<float>(out.quads_per_tile);
    out.tile_texel_step = static_cast<float>(out.quads_per_tile) / static_cast<float>(spans);
    out.far_field = config.far_field;
    out.view_distance_m = std::max(config.view_distance_m, tile_m);

    const float ms = std::clamp(config.morph_start, 0.05F, 0.95F);
    const float ratio = std::max(config.lod_distance_ratio, cdlod_min_distance_ratio(ms));
    const float leaf_m = static_cast<float>(cdlod_node_quads) * out.quad_m;
    float previous = 0.0F;
    for (std::uint32_t l = 0; l < cdlod_max_levels; ++l) {
        out.range[l] = leaf_m * ratio * static_cast<float>(1U << l);
        out.morph_start[l] = previous + ms * (out.range[l] - previous);
        previous = out.range[l];
    }
    if (config.far_field) {
        std::uint32_t top = 0;
        while (top + 1 < cdlod_max_levels && out.range[top] < out.view_distance_m) ++top;
        out.top_level = top;
    } else {
        out.top_level = out.tile_level;
    }
    return out;
}

std::array<glm::vec4, 6> cdlod_frustum_planes(const glm::mat4& view_proj_rel) {
    const glm::mat4 m = glm::transpose(view_proj_rel);
    return {m[3] + m[0], m[3] - m[0], m[3] + m[1], m[3] - m[1], m[2], m[3] - m[2]};
}

std::vector<CdlodNode> cdlod_roots(const CdlodLevels& levels, const CdlodView& view,
                                   std::span<const glm::ivec2> tiles) {
    std::vector<CdlodNode> roots;
    if (!levels.far_field) {
        for (const glm::ivec2& t : tiles) {
            roots.push_back({t * levels.quads_per_tile, levels.tile_level});
        }
        std::ranges::sort(roots, {}, [](const CdlodNode& n) {
            return std::pair(n.corner.y, n.corner.x);
        });
        return roots;
    }
    const std::int32_t size = levels.node_quads(levels.top_level);
    const float reach = levels.view_distance_m / levels.quad_m;
    const auto first = [&](float e) {
        return static_cast<std::int32_t>(std::floor((e - reach) / static_cast<float>(size)));
    };
    const auto last = [&](float e) {
        return static_cast<std::int32_t>(std::floor((e + reach) / static_cast<float>(size)));
    };
    const glm::vec2 e = view.eye_lattice;
    for (std::int32_t z = first(e.y); z <= last(e.y); ++z) {
        for (std::int32_t x = first(e.x); x <= last(e.x); ++x) {
            const glm::vec2 lo(static_cast<float>(x * size), static_cast<float>(z * size));
            const glm::vec2 d = glm::max(glm::max(lo - e, e - (lo + static_cast<float>(size))),
                                         glm::vec2(0.0F));
            if (glm::length(d) > reach) continue;
            roots.push_back({glm::ivec2(x, z) * size, levels.top_level});
        }
    }
    return roots;
}

std::vector<CdlodPatch> cdlod_select(const CdlodLevels& levels, const CdlodView& view,
                                     std::span<const CdlodNode> roots,
                                     const HeightComposite& heights) {
    return Selector(levels, view, heights).run(roots);
}

float cdlod_curvature_drop(float d, float radius) {
    if (radius <= 0.0F) return 0.0F;
    const float dd = std::min(d, radius);
    const float drop = dd * dd / (radius + std::sqrt(radius * radius - dd * dd));
    const float t = std::clamp((d - cdlod_curvature_start_m) /
                                   (cdlod_curvature_full_m - cdlod_curvature_start_m),
                               0.0F, 1.0F);
    return drop * (t * t * (3.0F - 2.0F * t));
}

float cdlod_horizon_distance(float eye_height, float min_height, float max_height,
                             float radius) {
    if (radius <= 0.0F) return std::numeric_limits<float>::infinity();
    // In double: 2R·a is ~1e10 for a 1 km altitude.
    const auto tangent = [r = static_cast<double>(radius)](double a) {
        a = std::max(a, 0.0);
        return std::sqrt(2.0 * r * a + a * a);
    };
    const double lo = std::min(min_height, max_height);
    return static_cast<float>(tangent(static_cast<double>(eye_height) - lo) +
                              tangent(static_cast<double>(max_height) - lo));
}

CdlodVertex cdlod_vertex(const CdlodLevels& levels, const CdlodView& view,
                         const HeightComposite& heights, const CdlodPatch& patch,
                         std::uint32_t gx, std::uint32_t gz) {
    const auto spacing = static_cast<float>(1U << patch.level);
    glm::vec2 p(static_cast<float>(patch.corner.x) + static_cast<float>(gx) * spacing,
                static_cast<float>(patch.corner.y) + static_cast<float>(gz) * spacing);
    const auto curved = [&](glm::vec2 at) {
        const glm::vec2 off = (at - view.eye_lattice) * levels.quad_m;
        return heights.height(at) - cdlod_curvature_drop(glm::length(off), view.planet_radius_m);
    };
    const float h0 = curved(p);
    const glm::vec3 rel((p.x - view.eye_lattice.x) * levels.quad_m, h0 - view.eye_height,
                        (p.y - view.eye_lattice.y) * levels.quad_m);
    const float d = glm::length(rel);
    const float start = levels.morph_start[patch.level];
    const float k = std::clamp((d - start) / (levels.range[patch.level] - start), 0.0F, 1.0F);
    // Odd grid coordinates slide onto their lower even neighbour.
    p.x -= static_cast<float>(gx & 1U) * spacing * k;
    p.y -= static_cast<float>(gz & 1U) * spacing * k;
    return {p, curved(p), k};
}

} // namespace engine::terrain
