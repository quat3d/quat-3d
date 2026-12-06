#include "engine/weather/snow_cover.hpp"

#include <algorithm>
#include <cmath>

#include "engine/core/pcg.hpp"

namespace engine::weather {

namespace {
[[nodiscard]] float saturate(float x) { return std::clamp(x, 0.0F, 1.0F); }
} // namespace

float smooth_step(float edge0, float edge1, float x) {
    const float t = saturate((x - edge0) / (edge1 - edge0));
    return t * t * (3.0F - 2.0F * t);
}

float snow_slope_threshold(float cover) { return 1.0F - 0.8F * saturate(cover); }

float snow_settle(float cover) { return saturate(cover * 3.0F); }

float snow_slope_cover(float normal_y, float cover, float noise) {
    const float x = (normal_y - snow_slope_threshold(cover)) / k_snow_slope_ramp + noise;
    const float t = saturate(x);
    return t * t * (3.0F - 2.0F * t) * snow_settle(cover);
}

float snow_burial(float bed_height, float depth) {
    return (1.0F - smooth_step(0.6F * depth, depth, bed_height)) *
           smooth_step(-0.14F, -0.05F, bed_height);
}

float snow_burial_filtered(std::span<const float, 16> bed_height, glm::vec2 frac, float depth) {
    const float wx[4] = {1.0F - frac.x, 1.0F, 1.0F, frac.x};
    const float wy[4] = {1.0F - frac.y, 1.0F, 1.0F, frac.y};
    float sum = 0.0F;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            sum += snow_burial(bed_height[static_cast<std::size_t>(y * 4 + x)], depth) * wx[x] * wy[y];
        }
    }
    return saturate(sum / (9.0F * k_snow_burial_full));
}

float snow_coverage(const SnowCoverInput& in) {
    const float cover = saturate(in.amount + in.high * saturate(in.amount * 4.0F) * 0.6F);
    const float slope = snow_slope_cover(in.normal_y, cover, in.noise);
    // A buried point shows the snow surface lying flat on the bed: the cover
    // flat ground has here.
    const float surface = snow_slope_cover(1.0F, cover, in.noise);
    return saturate(in.open) * std::max(slope, saturate(in.burial) * surface);
}

float wrap_diffuse(float n_dot_l, float wrap) {
    const float w = std::max(wrap, 0.0F);
    return saturate((n_dot_l + w) / (1.0F + w)) / (1.0F + w);
}

glm::vec3 snow_sparkle_facet(const glm::vec3& world_pos, const glm::vec3& n) {
    const glm::ivec3 cell = glm::ivec3(glm::floor(world_pos / k_snow_sparkle_cell_m));
    const glm::uvec3 h = core::pcg3d(glm::uvec3(cell));
    const glm::vec3 r{core::unit_float(h.x) * 2.0F - 1.0F, core::unit_float(h.y) * 2.0F - 1.0F,
                      core::unit_float(h.z) * 2.0F - 1.0F};
    return glm::normalize(n + r * 0.9F);
}

float snow_sparkle(const glm::vec3& world_pos, const glm::vec3& n, const glm::vec3& v,
                   const glm::vec3& l, float pixel_m) {
    const float fade = saturate((k_snow_sparkle_cell_m / std::max(pixel_m, 1e-5F) - 1.0F) * 0.5F);
    if (fade <= 0.0F) return 0.0F;
    const glm::vec3 facet = snow_sparkle_facet(world_pos, n);
    const glm::vec3 h = glm::normalize(l + v);
    const float glint = smooth_step(0.994F, 1.0F, glm::dot(facet, h));
    return glint * saturate(glm::dot(n, l)) * k_snow_sparkle_strength * fade;
}

float flake_drawn_size(float size_m, float pixel_m) {
    return std::clamp(size_m, pixel_m * k_flake_min_px, pixel_m * k_flake_max_px);
}

float flake_alpha(float size_m, float pixel_m, float dist_m) {
    const float size = flake_drawn_size(size_m, pixel_m);
    return k_flake_opacity * std::min(size_m / size, 1.0F) *
           smooth_step(k_flake_fade_near_m, k_flake_fade_far_m, dist_m);
}

} // namespace engine::weather
