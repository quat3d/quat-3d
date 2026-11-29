// Wind field CPU reference — mirrored operation for operation by
// assets/shaders/lib/wind_common.slang (keep the two in sync; the pass's
// entry point is assets/shaders/wind_field.slang).

#include "engine/weather/wind_field.hpp"

#include <algorithm>
#include <cmath>

#include "engine/weather/weather_state.hpp"

namespace engine::weather {

namespace {

constexpr std::uint32_t k_wrap = k_wind_lattice_period - 1U;

// pcg3d (Jarzynski & Olano 2020), as in the grass shaders.
[[nodiscard]] glm::uvec3 pcg3d(glm::uvec3 v) {
    v = v * 1664525U + 1013904223U;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16U;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v;
}

// Lattice value in [0, 1) at wrapped cell (x, y, z) of noise channel `seed`.
[[nodiscard]] float lattice(std::uint32_t x, std::uint32_t y, std::uint32_t z, std::uint32_t seed) {
    const glm::uvec3 h = pcg3d(glm::uvec3(x & k_wrap, y & k_wrap, (z & k_wrap) + seed * 1024U));
    return static_cast<float>(h.x >> 8U) * (1.0F / 16777216.0F);
}

[[nodiscard]] std::uint32_t cell(float floored) {
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(floored));
}

[[nodiscard]] float fade(float t) { return t * t * (3.0F - 2.0F * t); }

[[nodiscard]] float mix(float a, float b, float t) { return a * (1.0F - t) + b * t; }

// Periodic 2D value noise in [0, 1).
[[nodiscard]] float value_noise2(glm::vec2 p, std::uint32_t seed) {
    const glm::vec2 i = glm::floor(p);
    const glm::vec2 f = p - i;
    const std::uint32_t x0 = cell(i.x);
    const std::uint32_t y0 = cell(i.y);
    const float a = lattice(x0, y0, 0U, seed);
    const float b = lattice(x0 + 1U, y0, 0U, seed);
    const float c = lattice(x0, y0 + 1U, 0U, seed);
    const float d = lattice(x0 + 1U, y0 + 1U, 0U, seed);
    const float u = fade(f.x);
    const float v = fade(f.y);
    return mix(mix(a, b, u), mix(c, d, u), v);
}

// Periodic 3D value noise in [0, 1).
[[nodiscard]] float value_noise3(glm::vec3 p, std::uint32_t seed) {
    const glm::vec3 i = glm::floor(p);
    const glm::vec3 f = p - i;
    const std::uint32_t x0 = cell(i.x);
    const std::uint32_t y0 = cell(i.y);
    const std::uint32_t z0 = cell(i.z);
    const float u = fade(f.x);
    const float v = fade(f.y);
    const float w = fade(f.z);
    const float lo = mix(mix(lattice(x0, y0, z0, seed), lattice(x0 + 1U, y0, z0, seed), u),
                         mix(lattice(x0, y0 + 1U, z0, seed), lattice(x0 + 1U, y0 + 1U, z0, seed), u),
                         v);
    const float hi =
        mix(mix(lattice(x0, y0, z0 + 1U, seed), lattice(x0 + 1U, y0, z0 + 1U, seed), u),
            mix(lattice(x0, y0 + 1U, z0 + 1U, seed), lattice(x0 + 1U, y0 + 1U, z0 + 1U, seed), u),
            v);
    return mix(lo, hi, w);
}

[[nodiscard]] float wrapped(double cells) {
    const double period = static_cast<double>(k_wind_lattice_period);
    double r = std::fmod(cells, period);
    if (r < 0.0) r += period;
    return static_cast<float>(r);
}

[[nodiscard]] glm::vec2 heading_of(const WeatherState& s) {
    const float heading = glm::radians(s.wind_dir_deg);
    return {std::cos(heading), std::sin(heading)};
}

// Offset of the air's displacement in lattice cells along / across `dir`.
[[nodiscard]] glm::vec2 lattice_offset(glm::dvec2 displacement, glm::vec2 dir) {
    const glm::dvec2 d(static_cast<double>(dir.x), static_cast<double>(dir.y));
    const double along = displacement.x * d.x + displacement.y * d.y;
    const double across = displacement.y * d.x - displacement.x * d.y;
    return {wrapped(along / static_cast<double>(k_gust_along_m)),
            wrapped(across / static_cast<double>(k_gust_across_m))};
}

// The gust noise of one lattice (two octaves), in [0, 1).
[[nodiscard]] float gust_noise(const GustLattice& l, glm::vec2 xz) {
    constexpr float inv_gust_along = 1.0F / k_gust_along_m;
    constexpr float inv_gust_across = 1.0F / k_gust_across_m;
    const float along = xz.x * l.direction.x + xz.y * l.direction.y;
    const float across = xz.y * l.direction.x - xz.x * l.direction.y;
    const glm::vec2 g(along * inv_gust_along - l.offset.x, across * inv_gust_across - l.offset.y);
    return 0.65F * value_noise2(g, 1U) + 0.35F * value_noise2(g * 2.0F + glm::vec2(17.0F, 29.0F), 2U);
}

} // namespace

void WindAdvection::advance(const WeatherState& state, float dt) {
    const WeatherState s = sanitized(state);
    const glm::vec2 dir = heading_of(s);
    if (!oriented) {
        lattice_a = dir;
        lattice_b = dir;
        blend = 1.0F;
        oriented = true;
    }
    if (!(dt > 0.0F)) return;
    displacement_m += glm::dvec2(dir) * (static_cast<double>(s.wind_speed) * static_cast<double>(dt));
    time_s += static_cast<double>(dt);
    if (blend < 1.0F) {
        blend = std::min(1.0F, blend + dt / k_lattice_fade_s);
    } else if (glm::dot(dir, lattice_b) < std::cos(glm::radians(k_lattice_reorient_deg))) {
        lattice_a = lattice_b;
        lattice_b = dir;
        blend = 0.0F;
    }
}

WindFieldParams wind_field_params(const WeatherState& state, const WindAdvection& clock) {
    const WeatherState s = sanitized(state);
    WindFieldParams p;
    p.direction = heading_of(s);
    p.speed = s.wind_speed;
    p.gustiness = s.gustiness;
    p.turbulence = s.turbulence;
    const glm::vec2 dir_a = clock.oriented ? clock.lattice_a : p.direction;
    const glm::vec2 dir_b = clock.oriented ? clock.lattice_b : p.direction;
    const float w = clock.oriented ? std::clamp(clock.blend, 0.0F, 1.0F) : 1.0F;
    p.lattice[0] = {dir_a, lattice_offset(clock.displacement_m, dir_a)};
    p.lattice[1] = {dir_b, lattice_offset(clock.displacement_m, dir_b)};
    p.lattice_blend = w;
    p.lattice_norm = 1.0F / std::sqrt((1.0F - w) * (1.0F - w) + w * w);
    const double swirl = static_cast<double>(k_turbulence_m);
    p.swirl_offset = {wrapped(clock.displacement_m.x / swirl), wrapped(clock.displacement_m.y / swirl)};
    p.swirl_phase = wrapped(clock.time_s / static_cast<double>(k_turbulence_evolve_s));
    return p;
}

WindSample sample_wind(const WindFieldParams& p, glm::vec2 xz) {
    constexpr float inv_swirl = 1.0F / k_turbulence_m;
    const glm::vec2 dir = p.direction;

    // Gust fronts: bands across the wind sweeping downwind. While a new
    // lattice fades in, the two are blended preserving the noise's variance
    // (Heitz & Neyret 2018), so the fronts do not wash out mid-fade.
    const float w = p.lattice_blend;
    float dn = gust_noise(p.lattice[1], xz) - 0.5F;
    if (w < 1.0F) {
        dn = ((gust_noise(p.lattice[0], xz) - 0.5F) * (1.0F - w) + dn * w) * p.lattice_norm;
    }
    const float n = 0.5F + dn;
    const float t = std::clamp((n - 0.5F) * 3.5714286F, 0.0F, 1.0F);
    const float front = t * t * (3.0F - 2.0F * t);
    const float gust = 1.0F + p.gustiness * (1.6F * front - 0.35F);

    // Turbulence: an evolving, isotropic swirl drifting with the air.
    const glm::vec3 q(xz.x * inv_swirl - p.swirl_offset.x, xz.y * inv_swirl - p.swirl_offset.y,
                      p.swirl_phase);
    const float sx = value_noise3(q, 3U) * 2.0F - 1.0F;
    const float sz = value_noise3(q, 4U) * 2.0F - 1.0F;
    const float sv = value_noise3(q, 5U) * 2.0F - 1.0F;
    const float swirl = p.speed * p.turbulence * (0.6F + 0.4F * gust);

    const float h_along = p.speed * gust + swirl * 0.45F * sx;
    const float h_across = swirl * 0.45F * sz;
    WindSample out;
    out.velocity = {dir.x * h_along - dir.y * h_across, p.speed * p.turbulence * 0.12F * sv,
                    dir.y * h_along + dir.x * h_across};
    out.gust = gust;
    return out;
}

glm::vec3 wind_at(const WeatherState& state, const glm::vec3& position, double time_s) {
    const WeatherState s = sanitized(state);
    WindAdvection clock;
    clock.advance(s, 0.0F); // orients both lattices along the heading
    clock.displacement_m = glm::dvec2(heading_of(s)) * (static_cast<double>(s.wind_speed) * time_s);
    clock.time_s = time_s;
    return sample_wind(wind_field_params(s, clock), {position.x, position.z}).velocity;
}

float wind_profile(float height_above_ground_m) {
    const float z0 = k_wind_roughness_length_m;
    const float h = std::clamp(std::isfinite(height_above_ground_m) ? height_above_ground_m : 0.0F,
                               1.5F * z0, k_surface_layer_top_m);
    return std::log(h / z0) / std::log(k_wind_reference_height_m / z0);
}

} // namespace engine::weather
