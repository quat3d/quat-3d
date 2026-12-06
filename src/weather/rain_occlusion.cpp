// Rain-occlusion map geometry and splash placement (R13.2) — mirrored by
// assets/shaders/lib/precipitation_common.slang (keep them in step).

#include "engine/weather/rain_occlusion.hpp"

#include <algorithm>
#include <cmath>

namespace engine::weather {

namespace {

[[nodiscard]] std::uint32_t pcg(std::uint32_t v) {
    const std::uint32_t state = v * 747796405U + 2891336453U;
    const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
    return (word >> 22U) ^ word;
}

// Hash of a world cell, a cycle and a stream, in [0, 1).
[[nodiscard]] float cell_random(glm::ivec2 cell, std::uint32_t cycle, std::uint32_t seed,
                                std::uint32_t stream) {
    const auto x = static_cast<std::uint32_t>(cell.x);
    const auto z = static_cast<std::uint32_t>(cell.y);
    const std::uint32_t h = pcg(pcg(pcg(x ^ pcg(seed)) + z) + cycle * 31U + stream);
    return static_cast<float>(h >> 8U) * (1.0F / 16777216.0F);
}

// The cell of the window [b, b + grid) congruent to slot index `s` modulo
// the grid.
[[nodiscard]] int window_cell(int b, int s) {
    constexpr int g = static_cast<int>(k_splash_grid);
    int d = (s - b) % g;
    if (d < 0) d += g;
    return b + d;
}

[[nodiscard]] float quantise(float v, float step) { return std::round(v / step) * step; }

} // namespace

glm::vec3 precipitation_fall_direction(glm::vec2 wind_xz, float fall_speed) {
    const float speed = glm::length(wind_xz);
    if (!std::isfinite(speed) || !(fall_speed > 0.0F)) return {0.0F, -1.0F, 0.0F};
    const float tilt_deg = quantise(std::min(glm::degrees(std::atan2(speed, fall_speed)),
                                             k_fall_max_tilt_deg),
                                    k_fall_tilt_step_deg);
    if (tilt_deg <= 0.0F) return {0.0F, -1.0F, 0.0F};
    const float heading =
        glm::radians(quantise(glm::degrees(std::atan2(wind_xz.y, wind_xz.x)), k_fall_heading_step_deg));
    const float tilt = glm::radians(tilt_deg);
    return {std::sin(tilt) * std::cos(heading), -std::cos(tilt), std::sin(tilt) * std::sin(heading)};
}

glm::vec3 RainOcclusionFrame::to_map(const glm::vec3& world) const {
    const glm::vec3 d = world - origin;
    const float inv = 0.5F / half_extent_m;
    return {glm::dot(d, axis_u) * inv + 0.5F, glm::dot(d, axis_v) * inv + 0.5F,
            glm::dot(d, fall) / depth_m};
}

glm::vec3 RainOcclusionFrame::from_map(const glm::vec3& map) const {
    const float span = 2.0F * half_extent_m;
    return origin + axis_u * ((map.x - 0.5F) * span) + axis_v * ((map.y - 0.5F) * span) +
           fall * (map.z * depth_m);
}

glm::mat4 RainOcclusionFrame::view_proj() const {
    // clip = (2u - 1, 2v - 1, depth, 1).
    const float s = 1.0F / half_extent_m;
    const float z = 1.0F / depth_m;
    glm::mat4 m(0.0F);
    for (int c = 0; c < 3; ++c) {
        m[c][0] = axis_u[c] * s;
        m[c][1] = axis_v[c] * s;
        m[c][2] = fall[c] * z;
    }
    m[3][0] = -glm::dot(origin, axis_u) * s;
    m[3][1] = -glm::dot(origin, axis_v) * s;
    m[3][2] = -glm::dot(origin, fall) * z;
    m[3][3] = 1.0F;
    return m;
}

RainOcclusionFrame rain_occlusion_frame(const glm::vec3& camera, const glm::vec3& fall) {
    RainOcclusionFrame f;
    f.fall = glm::normalize(fall);
    // axis_v horizontal, perpendicular to the fall's heading; axis_u
    // completes a right-handed frame (u, v, fall).
    glm::vec3 v(0.0F, 0.0F, 1.0F);
    const glm::vec2 h(f.fall.x, f.fall.z);
    if (glm::length(h) > 1e-4F) {
        const glm::vec2 n = glm::normalize(h);
        v = {-n.y, 0.0F, n.x};
    }
    f.axis_v = v;
    f.axis_u = glm::normalize(glm::cross(v, f.fall));
    const float texel = f.texel_m();
    // Snap in the map's own plane (whole texels) and along the fall (metres).
    const float cu = std::floor(glm::dot(camera, f.axis_u) / texel) * texel;
    const float cv = std::floor(glm::dot(camera, f.axis_v) / texel) * texel;
    const float cd = std::floor(glm::dot(camera, f.fall)) - k_rain_occlusion_above_m;
    f.origin = f.axis_u * cu + f.axis_v * cv + f.fall * cd;
    return f;
}

float rain_occlusion_bias(const RainOcclusionFrame& frame) {
    return (0.5F * frame.texel_m() + 0.05F) / frame.depth_m;
}

bool rain_occluded(const RainOcclusionFrame& frame, const glm::vec3& world, float map_depth) {
    const glm::vec3 m = frame.to_map(world);
    if (m.x < 0.0F || m.x >= 1.0F || m.y < 0.0F || m.y >= 1.0F) return false;
    return m.z > map_depth + rain_occlusion_bias(frame);
}

glm::ivec2 splash_base_cell(glm::vec2 focus_xz) {
    const glm::vec2 c = glm::floor(focus_xz / k_splash_cell_m);
    const int half = static_cast<int>(k_splash_grid / 2);
    return {static_cast<int>(c.x) - half, static_cast<int>(c.y) - half};
}

float splash_window_fade(glm::ivec2 cell, glm::ivec2 base) {
    const float half = static_cast<float>(k_splash_grid) * 0.5F;
    const glm::vec2 from_centre = glm::vec2(cell - base) + 0.5F - half;
    const float d = glm::length(from_centre) / half;
    const float t = std::clamp((d - k_splash_fade_start) / (k_splash_fade_end - k_splash_fade_start),
                               0.0F, 1.0F);
    return 1.0F - t * t * (3.0F - 2.0F * t);
}

glm::ivec2 splash_cell(std::uint32_t slot, glm::ivec2 base) {
    const int sx = static_cast<int>(slot % k_splash_grid);
    const int sz = static_cast<int>(slot / k_splash_grid);
    return {window_cell(base.x, sx), window_cell(base.y, sz)};
}

Splash splash_of(glm::ivec2 cell, const SplashParams& p) {
    Splash s;
    const float phase = cell_random(cell, 0U, p.seed, 0U);
    const float t = p.cycles + phase;
    const float cycle_f = std::floor(t);
    const auto cycle = static_cast<std::uint32_t>(static_cast<std::int64_t>(cycle_f));
    s.age = t - cycle_f;
    s.active = cell_random(cell, cycle, p.seed, 1U) < p.rate;
    const glm::vec2 jitter(cell_random(cell, cycle, p.seed, 2U), cell_random(cell, cycle, p.seed, 3U));
    s.point_xz = (glm::vec2(cell) + jitter) * k_splash_cell_m;
    s.random = cell_random(cell, cycle, p.seed, 4U);
    return s;
}

bool splash_is_puff(glm::ivec2 cell, std::uint32_t seed, float snow_share) {
    return cell_random(cell, 0U, seed, 5U) < snow_share;
}

glm::vec2 splash_map_uv(const RainOcclusionFrame& frame, glm::vec2 point_xz) {
    const glm::vec3 m = frame.to_map({point_xz.x, 0.0F, point_xz.y});
    return {m.x, m.y};
}

} // namespace engine::weather
