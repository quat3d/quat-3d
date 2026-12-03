// Parallax occlusion mapping, CPU reference — see
// include/engine/renderer/parallax.hpp. Mirrors assets/shaders/lib/parallax.slang
// line for line; keep the two in step.

#include "engine/renderer/parallax.hpp"

#include <algorithm>
#include <cmath>

namespace engine::renderer {

namespace {

[[nodiscard]] float saturate(float x) { return std::clamp(x, 0.0F, 1.0F); }

[[nodiscard]] float shift_cos(const ParallaxFrame& f, glm::vec3 dir) {
    return std::max(glm::dot(dir, f.normal), parallax_min_cos);
}

[[nodiscard]] glm::vec2 parallax_shift(const ParallaxFrame& f, glm::vec3 dir, float depth_m,
                                       float& cos_out) {
    cos_out = shift_cos(f, dir);
    return -glm::vec2(glm::dot(f.grad_u, dir), glm::dot(f.grad_v, dir)) * (depth_m / cos_out);
}

} // namespace

ParallaxFrame parallax_frame(glm::vec3 dpdx, glm::vec3 dpdy, glm::vec2 duvdx, glm::vec2 duvdy,
                             glm::vec3 normal) {
    ParallaxFrame f;
    f.normal = normal;
    const glm::vec3 p2perp = glm::cross(dpdy, normal);
    const glm::vec3 p1perp = glm::cross(normal, dpdx);
    const float det = glm::dot(dpdx, p2perp);
    f.grad_u = p2perp * duvdx.x + p1perp * duvdy.x;
    f.grad_v = p2perp * duvdx.y + p1perp * duvdy.y;
    const float area = std::abs(glm::dot(glm::cross(f.grad_u, f.grad_v), normal));
    f.valid = std::abs(det) > 1e-20F && area > 1e-20F * det * det;
    const float inv = f.valid ? 1.0F / det : 0.0F;
    f.grad_u *= inv;
    f.grad_v *= inv;
    f.world_per_uv = f.valid ? std::abs(det) / std::sqrt(area) : 0.0F;
    return f;
}

float parallax_lod_fade(float lod) {
    return 1.0F - saturate((lod - parallax_fade_lod_start) /
                           (parallax_fade_lod_end - parallax_fade_lod_start));
}

float parallax_step_count(glm::vec2 shift, float cos_view, float texels_per_uv, float lod) {
    // floor(x + 0.5): SPIR-V's Round leaves halfway cases to the driver.
    const float by_angle = std::floor(
        parallax_max_steps + (parallax_min_steps - parallax_max_steps) * saturate(cos_view) + 0.5F);
    const float texels = glm::length(shift) * texels_per_uv / std::exp2(std::max(lod, 0.0F));
    return std::min(by_angle, std::max(parallax_min_steps, std::ceil(texels)));
}

ParallaxHit parallax_march(const HeightField& field, const ParallaxFrame& f, glm::vec3 to_eye,
                           const ParallaxParams& p) {
    ParallaxHit hit;
    hit.uv = p.uv;
    hit.depth = p.reference;
    hit.scale = p.fade_with_lod ? p.scale * parallax_lod_fade(p.lod) : p.scale;
    if (!f.valid || hit.scale <= 0.0F || glm::dot(to_eye, f.normal) <= 0.0F) {
        hit.scale = 0.0F;
        return hit;
    }
    const float depth_m = hit.scale * f.world_per_uv;
    float cos_view = 0.0F;
    const glm::vec2 shift = parallax_shift(f, to_eye, depth_m, cos_view);
    const glm::vec2 top = p.uv - p.reference * shift;
    const float n = parallax_step_count(shift, cos_view, p.texels_per_uv, p.lod);
    const float dd = 1.0F / n;

    float prev_d = 0.0F;
    float prev_f = -(1.0F - field(top));
    float d = 0.0F;
    float fd = prev_f;
    float i = 0.0F;
    if (prev_f < 0.0F) {
        for (i = 1.0F; i <= n; i += 1.0F) {
            d = i >= n ? 1.0F : i * dd;
            fd = d - (1.0F - field(top + d * shift));
            if (fd >= 0.0F) break;
            prev_d = d;
            prev_f = fd;
        }
        const float w = prev_f / (prev_f - fd);
        d = prev_d + (d - prev_d) * w;
    }
    hit.steps = i;
    hit.depth = d;
    hit.uv = top + d * shift;
    hit.travel = std::max(d - p.reference, 0.0F) * depth_m / cos_view;
    return hit;
}

float parallax_self_shadow(const HeightField& field, const ParallaxFrame& f, const ParallaxHit& hit,
                           glm::vec3 to_light, const ParallaxParams& p) {
    if (hit.scale <= 0.0F || hit.depth <= 0.0F || glm::dot(to_light, f.normal) <= 0.0F) return 1.0F;
    const float depth_m = hit.scale * f.world_per_uv;
    float cos_light = 0.0F;
    const glm::vec2 shift = parallax_shift(f, to_light, depth_m, cos_light);
    const float texels =
        glm::length(shift) * hit.depth * p.texels_per_uv / std::exp2(std::max(p.lod, 0.0F));
    const float m = std::clamp(std::ceil(texels), parallax_min_shadow_steps, parallax_max_shadow_steps);
    float occlusion = 0.0F;
    // k = m reaches the top plane, where the weight (1 - t) is 0: skip it.
    for (float k = 1.0F; k < m; k += 1.0F) {
        const float t = k / m;
        const float d = hit.depth * (1.0F - t);
        const float s = 1.0F - field(hit.uv - (hit.depth - d) * shift);
        occlusion = std::max(occlusion, (d - s) * (1.0F - t));
    }
    return 1.0F - saturate(occlusion * parallax_shadow_sharpness);
}

float parallax_reference_bricks(glm::vec2 uv) {
    const glm::vec2 cells(4.0F, 8.0F);
    glm::vec2 c = uv * cells;
    const float row = std::floor(c.y);
    c.x += 0.5F * (row - 2.0F * std::floor(row * 0.5F));
    const glm::vec2 fr = c - glm::floor(c);
    const glm::vec2 edge = glm::min(fr, glm::vec2(1.0F) - fr) / cells;
    const float joint = std::min(edge.x, edge.y);
    const float t = saturate(joint / 0.01F);
    return 0.15F + 0.85F * (t * t * (3.0F - 2.0F * t));
}

} // namespace engine::renderer
