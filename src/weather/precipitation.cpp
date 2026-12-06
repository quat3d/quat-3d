// Precipitation CPU references (R13.2) — mirrored by
// assets/shaders/lib/precipitation_common.slang and precipitation_sim.slang
// (keep them in step; tests/render/precipitation_gpu_test.cpp compares them).

#include "engine/weather/precipitation.hpp"

#include <algorithm>
#include <cmath>

#include "engine/weather/wind_field.hpp"

namespace engine::weather {

namespace {

constexpr float k_gravity = 9.81F;
constexpr float k_two_pi = 6.28318530718F;

// The shader's PCG hash (particle_common.slang particle_hash).
[[nodiscard]] std::uint32_t pcg(std::uint32_t v) {
    const std::uint32_t state = v * 747796405U + 2891336453U;
    const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
    return (word >> 22U) ^ word;
}

[[nodiscard]] float wrap_axis(float v, float centre, float half) {
    const float width = 2.0F * half;
    const float rel = v - (centre - half);
    return centre - half + (rel - std::floor(rel / width) * width);
}

} // namespace

float snow_frequency(float t_c) {
    // Dai (2008), GRL 35 L12802, Table 1, land, annual: snow frequency (%) =
    // a (tanh(b (T - c)) - d) with a = -48.2292, b = 0.7205, c = 1.1662,
    // d = 1.0223; normalised onto [0, 1] (the fit's ~1 % / ~97.5 %
    // asymptotes are fitting residue), which keeps the 50 % point at c.
    // R25.1's climate (snow_fraction) uses the same fit.
    constexpr double a = -48.2292;
    constexpr double b = 0.7205;
    constexpr double c = 1.1662;
    constexpr double d = 1.0223;
    if (!std::isfinite(t_c)) return 0.0F;
    const double lo = a * (1.0 - d);
    const double hi = -a * (1.0 + d);
    const double percent = a * (std::tanh(b * (static_cast<double>(t_c) - c)) - d);
    return static_cast<float>(std::clamp((percent - lo) / (hi - lo), 0.0, 1.0));
}

float sleet_mixing(float t_c) {
    const float f = snow_frequency(t_c);
    return 4.0F * f * (1.0F - f);
}

float snow_share(PrecipitationType type, float t_c) {
    const float mix = 0.5F * sleet_mixing(t_c);
    return type == PrecipitationType::snow ? 1.0F - mix : mix;
}

float rain_rate_mm_h(float intensity) {
    const float i = std::clamp(std::isfinite(intensity) ? intensity : 0.0F, 0.0F, 1.0F);
    return 50.0F * i * i;
}

float snow_rate_mm_h(float intensity) {
    const float i = std::clamp(std::isfinite(intensity) ? intensity : 0.0F, 0.0F, 1.0F);
    return 10.0F * i * i;
}

float marshall_palmer_lambda(float rain_rate) {
    // Marshall & Palmer (1948): lambda = 41 R^-0.21 cm^-1 = 4.1 R^-0.21 mm^-1.
    return 4.1F * std::pow(std::max(rain_rate, 0.1F), -0.21F);
}

float snow_size_lambda(float snow_rate) {
    // Sekhon & Srivastava (1970): lambda = 22.9 R^-0.45 cm^-1 (R mm/h of
    // melted water) = 2.29 R^-0.45 mm^-1.
    return 2.29F * std::pow(std::max(snow_rate, 0.1F), -0.45F);
}

float sample_diameter(float lambda, float u, float min_mm, float max_mm) {
    // Inverse CDF of exp(-lambda D) truncated to [min, max].
    const float lo = std::exp(-lambda * min_mm);
    const float hi = std::exp(-lambda * max_mm);
    const float q = lo - std::clamp(u, 0.0F, 1.0F) * (lo - hi);
    return std::clamp(-std::log(std::max(q, 1e-30F)) / lambda, min_mm, max_mm);
}

float drop_terminal_velocity(float diameter_mm) {
    // Atlas, Srivastava & Sekhon (1973).
    return std::max(9.65F - 10.3F * std::exp(-0.6F * diameter_mm), 0.3F);
}

float flake_terminal_velocity(float diameter_mm, float melt) {
    // Locatelli & Hobbs (1974), dry aggregates; wet flakes fall faster.
    return 0.8F * std::pow(std::max(diameter_mm, 0.1F), 0.16F) *
           (1.0F + 1.5F * std::clamp(melt, 0.0F, 1.0F));
}

float mean_fall_speed(float intensity, float share, float melt) {
    // The median volume diameter of an exponential distribution, D0 = 3.67 /
    // lambda (half the water falls in larger drops), speaks for the rain.
    const float rain_d = std::clamp(3.67F / marshall_palmer_lambda(rain_rate_mm_h(intensity)),
                                    k_drop_min_mm, k_drop_max_mm);
    const float flake_d = std::clamp(k_flake_per_melted * 3.67F / snow_size_lambda(snow_rate_mm_h(intensity)),
                                     k_flake_min_mm, k_flake_max_mm);
    const float s = std::clamp(share, 0.0F, 1.0F);
    return drop_terminal_velocity(rain_d) * (1.0F - s) + flake_terminal_velocity(flake_d, melt) * s;
}

std::uint32_t active_particles(const PrecipitationLayer& layer, float intensity) {
    const float i = std::clamp(std::isfinite(intensity) ? intensity : 0.0F, 0.0F, 1.0F);
    return std::min(layer.capacity,
                    static_cast<std::uint32_t>(std::lround(static_cast<double>(layer.capacity) * i)));
}

glm::vec3 layer_centre(const PrecipitationLayer& layer, const glm::vec3& camera,
                       const glm::vec3& forward) {
    glm::vec2 f(forward.x, forward.z);
    const float len = glm::length(f);
    f = len > 1e-6F ? f / len : glm::vec2(0.0F);
    const float ahead = layer.half_extents.x * k_layer_ahead;
    return {camera.x + f.x * ahead, camera.y, camera.z + f.y * ahead};
}

glm::vec3 wrap_into_volume(const glm::vec3& p, const glm::vec3& centre, const glm::vec3& half) {
    return {wrap_axis(p.x, centre.x, half.x), wrap_axis(p.y, centre.y, half.y),
            wrap_axis(p.z, centre.z, half.z)};
}

float layer_edge(const glm::vec3& p, const glm::vec3& centre, const glm::vec3& half) {
    const glm::vec3 d = p - centre;
    const float radial = std::sqrt(d.x * d.x + d.z * d.z) / half.x;
    return std::max(radial, std::abs(d.y) / half.y);
}

namespace {
[[nodiscard]] float smooth01(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] float layer_fade_out(const glm::vec3& p, const glm::vec3& centre, const glm::vec3& half) {
    return smooth01(k_layer_fade_start, k_layer_fade_end, layer_edge(p, centre, half));
}
} // namespace

float particle_layer_fade(std::uint32_t layer, const glm::vec3& p, const glm::vec3& near_centre,
                          const glm::vec3& near_half, const glm::vec3& mid_centre,
                          const glm::vec3& mid_half) {
    const float in_near = layer_fade_out(p, near_centre, near_half);
    if (layer == 0) return 1.0F - in_near;
    return in_near * (1.0F - layer_fade_out(p, mid_centre, mid_half));
}

float far_sheet_weight(const glm::vec3& q, const glm::vec3& near_centre, const glm::vec3& near_half,
                       const glm::vec3& mid_centre, const glm::vec3& mid_half, float mid_coverage) {
    const float near_fade = particle_layer_fade(0, q, near_centre, near_half, mid_centre, mid_half);
    const float mid_fade = particle_layer_fade(1, q, near_centre, near_half, mid_centre, mid_half);
    return std::clamp(1.0F - near_fade - mid_coverage * mid_fade, 0.0F, 1.0F);
}

float haze_optical_depth(float d, float extinction, float start, float end) {
    if (!(d > start)) return 0.0F;
    const float width = end - start;
    if (d >= end) return extinction * (0.5F * width + (d - end));
    // The integral of 3u^2 - 2u^3 over u = 0..t, times the band's width.
    const float t = (d - start) / width;
    return extinction * width * t * t * t * (1.0F - 0.5F * t);
}

glm::vec2 haze_ramp(const PrecipitationLayer& near_layer) {
    const float ahead = near_layer.half_extents.x * k_layer_ahead;
    return {std::max(k_layer_fade_start * near_layer.half_extents.x - ahead, 0.0F),
            k_layer_fade_end * near_layer.half_extents.x + ahead};
}

glm::vec3 streak_camera_velocity(const glm::vec3* previous, const glm::vec3& current, float dt) {
    if (previous == nullptr || !(dt > 0.0F)) return glm::vec3(0.0F);
    const glm::vec3 moved = current - *previous;
    const float distance = glm::length(moved);
    if (!std::isfinite(distance) || distance > k_near_layer.half_extents.x ||
        distance > 2.0F * k_streak_max_camera_speed_mps * dt) {
        return glm::vec3(0.0F); // a cut
    }
    const glm::vec3 v = moved / dt;
    const float speed = distance / dt;
    return speed > k_streak_max_camera_speed_mps ? v * (k_streak_max_camera_speed_mps / speed) : v;
}

float precipitation_random01(std::uint32_t seed, std::uint32_t index, std::uint32_t gen,
                             std::uint32_t stream) {
    const std::uint32_t h = pcg(pcg(index ^ pcg(seed ^ (gen * 0x9E3779B9U))) + stream);
    return static_cast<float>(h >> 8U) * (1.0F / 16777216.0F);
}

float particle_fall_speed(const PrecipitationParticle& p, float melt) {
    return is_flake(p) ? flake_terminal_velocity(p.diameter_mm, melt)
                       : drop_terminal_velocity(p.diameter_mm);
}

PrecipitationParticle respawn_particle(const PrecipitationStepParams& prm, std::uint32_t index,
                                       std::uint32_t gen, bool initial) {
    PrecipitationParticle p;
    const float u0 = precipitation_random01(prm.seed, index, gen, 0);
    const float u1 = precipitation_random01(prm.seed, index, gen, 1);
    const float u2 = precipitation_random01(prm.seed, index, gen, 2);
    const float u3 = precipitation_random01(prm.seed, index, gen, 3);
    const float u4 = precipitation_random01(prm.seed, index, gen, 4);
    const bool flake = u3 < prm.snow_share;
    p.state = (gen << 1U) | (flake ? 1U : 0U);
    p.diameter_mm = flake ? k_flake_per_melted *
                                sample_diameter(prm.snow_lambda, u4, k_flake_min_mm / k_flake_per_melted,
                                                k_flake_max_mm / k_flake_per_melted)
                          : sample_diameter(prm.rain_lambda, u4, k_drop_min_mm, k_drop_max_mm);
    const float fall = particle_fall_speed(p, prm.melt);
    const glm::vec3 h = prm.half_extents;
    // Initial fill: anywhere in the box; otherwise the top slice the
    // particle would have crossed this step, so respawns do not band.
    const float drop = initial ? u1 * 2.0F * h.y : u1 * std::min(fall * prm.dt, 2.0F * h.y);
    p.position = {prm.centre.x + (u0 * 2.0F - 1.0F) * h.x, prm.centre.y + h.y - drop,
                  prm.centre.z + (u2 * 2.0F - 1.0F) * h.z};
    p.velocity = {0.0F, -fall, 0.0F};
    return p;
}

void precipitation_step(PrecipitationParticle& p, std::uint32_t index,
                        const PrecipitationStepParams& prm, const glm::vec3& wind,
                        const OcclusionTest& occluded) {
    const float fall = particle_fall_speed(p, prm.melt);
    glm::vec3 target = wind * prm.wind_factor;
    target.y -= fall;
    if (is_flake(p)) {
        // Flakes zig-zag and tumble as they fall (Zikmunda & Vali 1972): a
        // per-flake horizontal oscillation around the air's motion.
        const float phase = precipitation_random01(prm.seed, index, generation(p), 5) * k_two_pi;
        const float rate = 1.5F + 2.0F * precipitation_random01(prm.seed, index, generation(p), 6);
        const float a = prm.time_s * rate + phase;
        target.x += prm.flutter * std::sin(a);
        target.z += prm.flutter * std::cos(a * 0.77F);
    }
    // Aerodynamic response time v_t / g (Stokes-like drag at terminal speed).
    const float tau = fall / k_gravity;
    const float k = 1.0F - std::exp(-prm.dt / tau);
    p.velocity += (target - p.velocity) * k;
    // Wrap first: the box followed the camera since the last step, and the
    // torus re-files every particle the camera left behind (in all three
    // axes) without changing the density. Only then can the bottom be
    // crossed, and only by falling.
    const glm::vec3 inside = wrap_into_volume(p.position, prm.centre, prm.half_extents);
    const glm::vec3 moved = inside + p.velocity * prm.dt;
    const float bottom = prm.centre.y - prm.half_extents.y;
    if (moved.y < bottom || (occluded && occluded(moved))) {
        p = respawn_particle(prm, index, generation(p) + 1U, false);
        return;
    }
    // Out of the sides: the other side; above the top (an updraft): the
    // bottom of the column.
    p.position = wrap_into_volume(moved, prm.centre, prm.half_extents);
}

} // namespace engine::weather
