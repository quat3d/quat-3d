// Deferred decals: the GPU record and the CPU reference of lib/decal.slang /
// decal_cull.slang — see include/engine/renderer/decal.hpp.

#include "engine/renderer/decal.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace engine::renderer {

namespace {

constexpr float k_pi = 3.14159265358979323846F;

[[nodiscard]] float finite_or(float v, float fallback) { return std::isfinite(v) ? v : fallback; }

[[nodiscard]] float clamped(float v, float lo, float hi, float fallback) {
    return std::clamp(finite_or(v, fallback), lo, hi);
}

// GLSL smoothstep; equal edges give a hard step at the edge.
[[nodiscard]] float smoothstep(float e0, float e1, float x) {
    if (!(e1 > e0)) return x >= e1 ? 1.0F : 0.0F;
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] glm::vec3 row_apply(const glm::vec4 (&rows)[3], const glm::vec3& p) {
    const glm::vec4 h(p, 1.0F);
    return {glm::dot(rows[0], h), glm::dot(rows[1], h), glm::dot(rows[2], h)};
}

[[nodiscard]] glm::vec3 row_linear(const glm::vec4 (&rows)[3], const glm::vec3& v) {
    return {glm::dot(glm::vec3(rows[0]), v), glm::dot(glm::vec3(rows[1]), v),
            glm::dot(glm::vec3(rows[2]), v)};
}

[[nodiscard]] glm::vec3 box_column(const DecalGpu& d, int c) {
    return {d.box_to_world[0][c], d.box_to_world[1][c], d.box_to_world[2][c]};
}

// Distance from `camera` to the nearest point of the box.
[[nodiscard]] float box_distance(const DecalGpu& d, const glm::vec3& camera) {
    const glm::vec3 q = glm::clamp(decal_local(d, camera), glm::vec3(-0.5F), glm::vec3(0.5F));
    return glm::length(row_apply(d.box_to_world, q) - camera);
}

[[nodiscard]] bool finite_matrix(const glm::mat4& m) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            if (!std::isfinite(m[c][r])) return false;
        }
    }
    return true;
}

} // namespace

std::optional<DecalGpu> make_decal_gpu(const glm::mat4& world, const DecalLook& look) {
    if (!finite_matrix(world)) return std::nullopt;
    constexpr float k_eps = 1e-6F;
    if (std::abs(world[0][3]) > k_eps || std::abs(world[1][3]) > k_eps ||
        std::abs(world[2][3]) > k_eps || std::abs(world[3][3] - 1.0F) > k_eps) {
        return std::nullopt; // not affine
    }
    const float det = glm::determinant(glm::mat3(world));
    // Each axis at least ~1 mm long: a flatter box covers nothing.
    if (!std::isfinite(det) || std::abs(det) < 1e-9F) return std::nullopt;
    const glm::mat4 inv = glm::inverse(world);
    if (!finite_matrix(inv)) return std::nullopt;

    DecalGpu d;
    for (int r = 0; r < 3; ++r) {
        d.box_to_world[r] = {world[0][r], world[1][r], world[2][r], world[3][r]};
        d.world_to_box[r] = {inv[0][r], inv[1][r], inv[2][r], inv[3][r]};
    }
    const DecalLook def{};
    d.color = {clamped(look.color.r, 0.0F, 1.0F, def.color.r),
               clamped(look.color.g, 0.0F, 1.0F, def.color.g),
               clamped(look.color.b, 0.0F, 1.0F, def.color.b),
               clamped(look.color.a, 0.0F, 1.0F, def.color.a)};
    d.surface = {clamped(look.roughness, 0.0F, 1.0F, def.roughness),
                 clamped(look.metallic, 0.0F, 1.0F, def.metallic),
                 clamped(look.normal_strength, 0.0F, 4.0F, def.normal_strength),
                 clamped(look.edge_fade, 0.0F, 1.0F, def.edge_fade)};
    const float start = clamped(look.angle_fade_start_deg, 0.0F, 90.0F, def.angle_fade_start_deg);
    const float end = clamped(look.angle_fade_end_deg, start, 90.0F, def.angle_fade_end_deg);
    const float distance = std::max(finite_or(look.fade_distance, 0.0F), 0.0F);
    const float length = std::clamp(finite_or(look.fade_length, def.fade_length), 0.0F, distance);
    d.fade = {std::cos(start * k_pi / 180.0F), std::cos(end * k_pi / 180.0F), distance, length};
    d.emissive = {std::max(finite_or(look.emissive.r, 0.0F), 0.0F),
                  std::max(finite_or(look.emissive.g, 0.0F), 0.0F),
                  std::max(finite_or(look.emissive.b, 0.0F), 0.0F), 0.0F};
    std::uint32_t flags = look.channels & decal_channel_mask;
    if (det < 0.0F) flags |= decal_flag_mirrored;
    d.textures = {look.albedo_slot, look.normal_slot, look.orm_slot, flags};
    return d;
}

glm::vec3 decal_local(const DecalGpu& d, const glm::vec3& p) { return row_apply(d.world_to_box, p); }

bool decal_inside(const glm::vec3& local) {
    return std::abs(local.x) <= 0.5F && std::abs(local.y) <= 0.5F && std::abs(local.z) <= 0.5F;
}

glm::vec2 decal_uv(const glm::vec3& local) { return {local.x + 0.5F, local.z + 0.5F}; }

glm::vec3 decal_axis_u(const DecalGpu& d) { return glm::normalize(box_column(d, 0)); }

glm::vec3 decal_axis_n(const DecalGpu& d) { return glm::normalize(box_column(d, 1)); }

float decal_angle_fade(const DecalGpu& d, const glm::vec3& n) {
    const float facing = glm::dot(n, decal_axis_n(d));
    if (facing <= 0.0F) return 0.0F;
    return smoothstep(d.fade.y, d.fade.x, facing);
}

float decal_edge_fade(const DecalGpu& d, float local_y) {
    const float e = d.surface.w;
    if (e <= 0.0F) return 1.0F;
    return 1.0F - smoothstep(1.0F - e, 1.0F, std::abs(local_y) * 2.0F);
}

float decal_distance_fade(const DecalGpu& d, const glm::vec3& camera) {
    const float distance = d.fade.z;
    if (distance <= 0.0F) return 1.0F;
    return 1.0F - smoothstep(distance - d.fade.w, distance, box_distance(d, camera));
}

glm::vec3 decal_reorient_normal(const DecalGpu& d, const glm::vec3& n, const glm::vec3& ts) {
    glm::vec3 t = decal_axis_u(d);
    t -= n * glm::dot(n, t);
    if (glm::dot(t, t) < 1e-8F) {
        // The u axis along the normal (a surface facing sideways to the
        // projector, faded out anyway): any tangent keeps the frame valid.
        t = std::abs(n.y) < 0.99F ? glm::cross(glm::vec3(0.0F, 1.0F, 0.0F), n)
                                  : glm::cross(glm::vec3(1.0F, 0.0F, 0.0F), n);
    }
    t = glm::normalize(t);
    glm::vec3 b = glm::cross(n, t);
    if ((d.textures.w & decal_flag_mirrored) != 0U) b = -b;
    return glm::normalize(t * ts.x + b * ts.y + n * ts.z);
}

DecalUvGradients decal_uv_gradients(const DecalGpu& d, const glm::mat4& inv_view_proj,
                                    glm::vec2 pixel, glm::vec2 extent, const glm::vec3& p,
                                    const glm::vec3& n, float max_footprint) {
    const auto offset_uv = [&](glm::vec2 offset) -> glm::vec2 {
        const glm::vec2 ndc = (pixel + 0.5F + offset) / extent * 2.0F - 1.0F;
        glm::vec4 a = inv_view_proj * glm::vec4(ndc, 0.0F, 1.0F);
        glm::vec4 b = inv_view_proj * glm::vec4(ndc, 1.0F, 1.0F);
        const glm::vec3 o = glm::vec3(a) / a.w;
        const glm::vec3 dir = glm::vec3(b) / b.w - o;
        const float denom = glm::dot(dir, n);
        glm::vec2 duv(max_footprint, 0.0F);
        if (std::abs(denom) > 1e-12F) {
            const glm::vec3 hit = o + dir * (glm::dot(p - o, n) / denom);
            const glm::vec3 dq = row_linear(d.world_to_box, hit - p);
            duv = {dq.x, dq.z};
        }
        const float len = glm::length(duv);
        if (!(len <= max_footprint)) duv *= max_footprint / (std::isfinite(len) ? len : 1.0F);
        return duv;
    };
    return {offset_uv({1.0F, 0.0F}), offset_uv({0.0F, 1.0F})};
}

DecalBoundsGpu decal_screen_bounds(const DecalGpu& d, const glm::mat4& view_proj,
                                   glm::vec2 extent, const glm::vec3& camera) {
    DecalBoundsGpu out; // empty
    const float fade = decal_distance_fade(d, camera);
    if (fade <= 0.0F) return out;
    std::array<glm::vec4, 8> clip{};
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 q((i & 1) != 0 ? 0.5F : -0.5F, (i & 2) != 0 ? 0.5F : -0.5F,
                          (i & 4) != 0 ? 0.5F : -0.5F);
        clip[static_cast<std::size_t>(i)] = view_proj * glm::vec4(row_apply(d.box_to_world, q), 1.0F);
    }
    // Outside the frustum: every corner beyond one clip plane (Vulkan depth 0..w).
    const auto all_out = [&](auto outside) {
        return std::all_of(clip.begin(), clip.end(), outside);
    };
    if (all_out([](const glm::vec4& c) { return c.x < -c.w; }) ||
        all_out([](const glm::vec4& c) { return c.x > c.w; }) ||
        all_out([](const glm::vec4& c) { return c.y < -c.w; }) ||
        all_out([](const glm::vec4& c) { return c.y > c.w; }) ||
        all_out([](const glm::vec4& c) { return c.z < 0.0F; }) ||
        all_out([](const glm::vec4& c) { return c.z > c.w; })) {
        return out;
    }
    constexpr float k_min_w = 1e-5F;
    glm::vec2 lo(std::numeric_limits<float>::max());
    glm::vec2 hi(-std::numeric_limits<float>::max());
    float zlo = 1.0F;
    float zhi = 0.0F;
    bool behind = false;
    for (const glm::vec4& c : clip) {
        if (c.w <= k_min_w) {
            behind = true;
            continue;
        }
        const glm::vec3 ndc = glm::vec3(c) / c.w;
        lo = glm::min(lo, glm::vec2(ndc));
        hi = glm::max(hi, glm::vec2(ndc));
        zlo = std::min(zlo, ndc.z);
        zhi = std::max(zhi, ndc.z);
    }
    if (behind) {
        // The box reaches behind the camera: its projection is unbounded.
        lo = glm::vec2(-1.0F);
        hi = glm::vec2(1.0F);
        zlo = 0.0F;
        zhi = 1.0F;
    }
    const glm::vec2 pmin = glm::floor((lo * 0.5F + 0.5F) * extent);
    const glm::vec2 pmax = glm::floor((hi * 0.5F + 0.5F) * extent);
    const glm::vec2 last = extent - 1.0F;
    out.rect = {std::max(pmin.x, 0.0F), std::max(pmin.y, 0.0F), std::min(pmax.x, last.x),
                std::min(pmax.y, last.y)};
    out.depth = {std::clamp(zlo, 0.0F, 1.0F), std::clamp(zhi, 0.0F, 1.0F), fade, 0.0F};
    if (decal_bounds_empty(out)) out.rect = {1.0F, 1.0F, 0.0F, 0.0F};
    return out;
}

bool decal_bounds_empty(const DecalBoundsGpu& b) { return b.rect.x > b.rect.z || b.rect.y > b.rect.w; }

std::vector<std::uint32_t> select_decals(std::span<const DecalCandidate> candidates,
                                         const glm::vec3& camera, std::size_t max_count,
                                         const DecalView* view) {
    struct Kept {
        const DecalCandidate* c;
        std::uint32_t index;
        float distance;
    };
    std::vector<Kept> kept;
    kept.reserve(candidates.size());
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const DecalCandidate& c = candidates[i];
        if (decal_distance_fade(c.gpu, camera) <= 0.0F) continue;
        if (view != nullptr &&
            decal_bounds_empty(decal_screen_bounds(c.gpu, view->view_proj, view->extent, camera))) {
            continue; // the GPU cull would drop it: do not let it take a slot
        }
        kept.push_back({&c, static_cast<std::uint32_t>(i), box_distance(c.gpu, camera)});
    }
    if (kept.size() > max_count) {
        const auto nth = kept.begin() + static_cast<std::ptrdiff_t>(max_count);
        std::nth_element(kept.begin(), nth, kept.end(), [](const Kept& a, const Kept& b) {
            return a.distance != b.distance ? a.distance < b.distance
                                            : a.c->sequence < b.c->sequence;
        });
        kept.erase(nth, kept.end());
    }
    std::sort(kept.begin(), kept.end(), [](const Kept& a, const Kept& b) {
        return a.c->sort_order != b.c->sort_order ? a.c->sort_order < b.c->sort_order
                                                  : a.c->sequence < b.c->sequence;
    });
    std::vector<std::uint32_t> out;
    out.reserve(kept.size());
    for (const Kept& k : kept) out.push_back(k.index);
    return out;
}

} // namespace engine::renderer
