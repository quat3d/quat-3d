// Ambient illuminance estimate — see include/engine/renderer/ambient_illuminance.hpp.
#include "engine/renderer/ambient_illuminance.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "engine/core/photometric_units.hpp"
#include "engine/renderer/photometry.hpp"

namespace engine::renderer::photometry {

namespace {

struct AtmosphereSample {
    float elevation_deg;
    float sun_transmittance; // luminance-weighted, at ground level
    float sky_lux;           // horizontal sky illuminance, reference sun
};

// Cooked on lavapipe from AtmospherePass's transmittance (256x64) and sky
// irradiance (128x1) LUTs, sampled as ground_irradiance_from does (#211).
// GpuAmbientIlluminance.TableMatchesTheAtmosphereLuts re-measures them.
constexpr std::array<AtmosphereSample, 26> k_atmosphere{{
    {-10.0F, 0.0F, 0.0115975F}, {-9.0F, 0.0F, 0.0217014F}, {-8.0F, 0.0F, 0.550094F},
    {-7.0F, 0.0F, 1.63702F},    {-6.0F, 0.0F, 5.02515F},   {-5.0F, 0.0F, 21.4253F},
    {-4.0F, 0.0F, 66.859F},     {-3.0F, 0.0F, 159.313F},   {-2.0F, 0.0F, 325.542F},
    {-1.0F, 0.0F, 619.089F},    {0.0F, 0.0F, 1013.98F},    {1.0F, 0.0560468F, 1452.28F},
    {2.0F, 0.110017F, 1889.72F}, {3.0F, 0.167962F, 2315.62F}, {4.0F, 0.225108F, 2708.05F},
    {5.0F, 0.278862F, 3063.27F}, {6.0F, 0.328673F, 3382.35F}, {8.0F, 0.413941F, 3923.75F},
    {10.0F, 0.48248F, 4365.5F},  {13.0F, 0.561751F, 4896.28F}, {16.0F, 0.620317F, 5318.81F},
    {20.0F, 0.677868F, 5775.36F}, {30.0F, 0.764056F, 6627.38F}, {45.0F, 0.825969F, 7523.88F},
    {60.0F, 0.855353F, 8146.12F}, {90.0F, 0.868647F, 8555.24F},
}};

// The table interval holding `e` (clamped to the table) and the fraction in it.
struct Bracket {
    const AtmosphereSample* lo;
    const AtmosphereSample* hi;
    float t;
};

[[nodiscard]] Bracket bracket(float elevation_deg) {
    const float e = std::clamp(elevation_deg, k_atmosphere.front().elevation_deg,
                               k_atmosphere.back().elevation_deg);
    std::size_t i = 1;
    while (i + 1 < k_atmosphere.size() && k_atmosphere[i].elevation_deg < e) ++i;
    const AtmosphereSample& a = k_atmosphere[i - 1];
    const AtmosphereSample& b = k_atmosphere[i];
    return {&a, &b, (e - a.elevation_deg) / (b.elevation_deg - a.elevation_deg)};
}

} // namespace

float atmosphere_sun_transmittance(float elevation_deg) {
    if (!std::isfinite(elevation_deg) || elevation_deg <= 0.0F) return 0.0F;
    const Bracket b = bracket(elevation_deg);
    return b.lo->sun_transmittance + b.t * (b.hi->sun_transmittance - b.lo->sun_transmittance);
}

float atmosphere_sky_illuminance_lux(float elevation_deg) {
    if (!std::isfinite(elevation_deg)) return 0.0F;
    // Geometric: the skylight spans decades across twilight (as the LUT's
    // own sampling, sample_sky_irradiance).
    const Bracket b = bracket(elevation_deg);
    return std::exp2(std::log2(b.lo->sky_lux) +
                     b.t * (std::log2(b.hi->sky_lux) - std::log2(b.lo->sky_lux)));
}

float estimate_ambient_illuminance_lux(const SunIllumination& sun) {
    float lux = k_night_sky_floor_lux;
    if (!std::isfinite(sun.elevation_deg)) return lux;
    const float sin_e = std::sin(sun.elevation_deg * std::numbers::pi_v<float> / 180.0F);
    const float normal_lux = std::max(sun.intensity_units, 0.0F) * core::photometry::k_nits_per_unit;
    if (sin_e > 0.0F) {
        const float t = sun.through_atmosphere ? atmosphere_sun_transmittance(sun.elevation_deg)
                                               : 1.0F;
        lux += normal_lux * t * sin_e;
    }
    if (sun.through_atmosphere) lux += atmosphere_sky_illuminance_lux(sun.elevation_deg);
    return lux;
}

} // namespace engine::renderer::photometry
