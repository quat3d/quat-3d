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
// irradiance (128x1) LUTs, sampled as ground_irradiance_from does (#211);
// re-cooked for R27.4's sky irradiance (the planet's shadow integrated
// analytically per step: smooth through twilight, where the midpoint test
// had a 25x step between -9 and -8 degrees). Cooked by
//   engine_tests --gtest_also_run_disabled_tests \
//                --gtest_filter=GpuAmbientIlluminance.DISABLED_CookTable
// (tests/render/ambient_illuminance_gpu_test.cpp, which prints these rows);
// GpuAmbientIlluminance.TableMatchesTheAtmosphereLuts re-measures them.
constexpr std::array<AtmosphereSample, 26> k_atmosphere{{
    {-10.0F, 0.0F, 0.042006F}, {-9.0F, 0.0F, 0.139459F}, {-8.0F, 0.0F, 0.870911F},
    {-7.0F, 0.0F, 2.45435F}, {-6.0F, 0.0F, 6.69197F}, {-5.0F, 0.0F, 24.0467F},
    {-4.0F, 0.0F, 69.7962F}, {-3.0F, 0.0F, 160.684F}, {-2.0F, 0.0F, 325.25F},
    {-1.0F, 0.0F, 613.373F}, {0.0F, 0.0F, 1000.38F}, {1.0F, 0.0560415F, 1434.32F},
    {2.0F, 0.11001F, 1870.49F}, {3.0F, 0.167954F, 2297.9F}, {4.0F, 0.225099F, 2693.7F},
    {5.0F, 0.278853F, 3053.91F}, {6.0F, 0.328663F, 3378.45F}, {8.0F, 0.413932F, 3933.74F},
    {10.0F, 0.48247F, 4390.15F}, {13.0F, 0.561744F, 4940.94F}, {16.0F, 0.620311F, 5383.01F},
    {20.0F, 0.677862F, 5863.19F}, {30.0F, 0.764051F, 6757.75F}, {45.0F, 0.825965F, 7691.98F},
    {60.0F, 0.855351F, 8335.63F}, {90.0F, 0.868644F, 8760.04F},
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
