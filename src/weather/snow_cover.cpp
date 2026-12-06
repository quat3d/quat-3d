#include "engine/weather/snow_cover.hpp"

#include <algorithm>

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

float snow_slope_cover(float geometric_normal_y, float cover, float noise) {
    const float x = (geometric_normal_y - snow_slope_threshold(cover)) / k_snow_slope_ramp + noise;
    const float t = saturate(x);
    return t * t * (3.0F - 2.0F * t) * snow_settle(cover);
}

float snow_burial(float bed_height, float depth) {
    return (1.0F - smooth_step(0.6F * depth, depth, bed_height)) *
           smooth_step(-0.1F, -0.02F, bed_height);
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
    return sum / 9.0F;
}

float snow_coverage(const SnowCoverInput& in) {
    const float cover = saturate(in.amount + in.high * saturate(in.amount * 4.0F) * 0.6F);
    const float slope = snow_slope_cover(in.geometric_normal_y, cover, in.noise);
    // A buried point shows the snow surface lying flat on the bed: the cover
    // flat ground has here.
    const float surface = snow_slope_cover(1.0F, cover, in.noise);
    return saturate(in.open) * std::max(slope, saturate(in.burial) * surface);
}

float wrap_diffuse(float n_dot_l, float wrap) {
    const float w = std::max(wrap, 0.0F);
    return saturate((n_dot_l + w) / (1.0F + w)) / (1.0F + w);
}

} // namespace engine::weather
