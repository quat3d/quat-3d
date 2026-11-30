// Ambient illuminance estimate — see include/engine/renderer/ambient_illuminance.hpp.
#include "engine/renderer/ambient_illuminance.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>

#include "engine/core/photometric_units.hpp"
#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/atmosphere_settings.hpp"
#include "engine/renderer/hdri_math.hpp"
#include "engine/renderer/photometry.hpp"

namespace engine::renderer::photometry {

namespace {

// Cooked on lavapipe from AtmospherePass's transmittance (256x64) and sky
// irradiance (128x1) LUTs, sampled as ground_irradiance_from does (#211);
// re-cooked for R27.4's sky irradiance (the planet's shadow integrated
// analytically per step: smooth through twilight, where the midpoint test
// had a 25x step between -9 and -8 degrees). Cooked by
//   engine_tests --gtest_also_run_disabled_tests \
//                --gtest_filter=GpuAmbientIlluminance.DISABLED_CookTable
// (tests/render/ambient_illuminance_gpu_test.cpp: cook_ambient_table below
// on the default medium's LUTs, printed in source form);
// GpuAmbientIlluminance.TableMatchesTheAtmosphereLuts re-measures them. The
// renderer cooks its own from the live LUTs (#271); this is the default
// medium's, the deterministic reference.
constexpr AmbientTable k_atmosphere{{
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

[[nodiscard]] Bracket bracket(const AmbientTable& table, float elevation_deg) {
    const float e = std::clamp(elevation_deg, table.front().elevation_deg,
                               table.back().elevation_deg);
    std::size_t i = 1;
    while (i + 1 < table.size() && table[i].elevation_deg < e) ++i;
    const AtmosphereSample& a = table[i - 1];
    const AtmosphereSample& b = table[i];
    return {&a, &b, (e - a.elevation_deg) / (b.elevation_deg - a.elevation_deg)};
}

// Clamp-to-edge bilinear fetch of a row-major RGBA LUT (the device sampler).
[[nodiscard]] glm::vec3 bilinear(std::span<const glm::vec4> t, int w, int h, float u, float v) {
    const float x = u * static_cast<float>(w) - 0.5F;
    const float y = v * static_cast<float>(h) - 0.5F;
    const int x0 = std::clamp(static_cast<int>(std::floor(x)), 0, w - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(y)), 0, h - 1);
    const int x1 = std::min(x0 + 1, w - 1);
    const int y1 = std::min(y0 + 1, h - 1);
    const float fx = std::clamp(x - std::floor(x), 0.0F, 1.0F);
    const float fy = std::clamp(y - std::floor(y), 0.0F, 1.0F);
    const auto at = [&](int i, int j) {
        return glm::vec3(t[static_cast<std::size_t>(j) * static_cast<std::size_t>(w) +
                           static_cast<std::size_t>(i)]);
    };
    return glm::mix(glm::mix(at(x0, y0), at(x1, y0), fx), glm::mix(at(x0, y1), at(x1, y1), fx),
                    fy);
}

// lib/atmosphere.slang sample_transmittance at ground level
// (transmittance_uv_from), luminance-weighted; 0 below the horizon.
[[nodiscard]] float lut_sun_transmittance(std::span<const glm::vec4> t, float elevation_deg) {
    const float mu = std::sin(elevation_deg * std::numbers::pi_v<float> / 180.0F);
    if (mu <= 0.0F) return 0.0F;
    constexpr float rg = atmosphere_ground_radius_km;
    constexpr float rt = atmosphere_top_radius_km;
    const float r = rg + 1e-3F;
    const float h = std::sqrt(rt * rt - rg * rg);
    const float rho = std::sqrt(std::max(r * r - rg * rg, 0.0F));
    const float d =
        std::max(0.0F, -r * mu + std::sqrt(std::max(r * r * (mu * mu - 1.0F) + rt * rt, 0.0F)));
    const float d_min = rt - r;
    const float d_max = rho + h;
    constexpr VkExtent2D e = AtmospherePass::transmittance_extent;
    return luminance(bilinear(t, static_cast<int>(e.width), static_cast<int>(e.height),
                              (d - d_min) / std::max(d_max - d_min, 1e-6F), rho / h));
}

// lib/atmosphere.slang sample_sky_irradiance (geometric between texels), in
// lux for the reference sun.
[[nodiscard]] float lut_sky_lux(std::span<const glm::vec4> s, float elevation_deg) {
    const float mu = std::sin(elevation_deg * std::numbers::pi_v<float> / 180.0F);
    const float n = static_cast<float>(s.size() - 1);
    const float x = std::clamp((mu + 0.5F) / 1.5F, 0.0F, 1.0F) * n;
    const auto i0 = static_cast<std::size_t>(std::min(x, n - 1.0F));
    const float f = x - static_cast<float>(i0);
    const glm::vec3 a = glm::max(glm::vec3(s[i0]), glm::vec3(1e-30F));
    const glm::vec3 b = glm::max(glm::vec3(s[i0 + 1]), glm::vec3(1e-30F));
    return luminance(glm::exp2(glm::mix(glm::log2(a), glm::log2(b), f))) * k_sun_reference_lux;
}

} // namespace

const AmbientTable& default_ambient_table() { return k_atmosphere; }

AmbientTable cook_ambient_table(std::span<const glm::vec4> transmittance,
                                std::span<const glm::vec4> sky_irradiance) {
    constexpr VkExtent2D te = AtmospherePass::transmittance_extent;
    constexpr VkExtent2D se = AtmospherePass::sky_irradiance_extent;
    if (transmittance.size() < static_cast<std::size_t>(te.width) * te.height ||
        sky_irradiance.size() < static_cast<std::size_t>(se.width) * se.height) {
        return k_atmosphere;
    }
    const auto sky = sky_irradiance.first(static_cast<std::size_t>(se.width) * se.height);
    AmbientTable out{};
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float e = k_ambient_table_elevations[i];
        out[i] = {e, lut_sun_transmittance(transmittance, e), lut_sky_lux(sky, e)};
    }
    return out;
}

float atmosphere_sun_transmittance(float elevation_deg, const AmbientTable& table) {
    if (!std::isfinite(elevation_deg) || elevation_deg <= 0.0F) return 0.0F;
    const Bracket b = bracket(table, elevation_deg);
    return b.lo->sun_transmittance + b.t * (b.hi->sun_transmittance - b.lo->sun_transmittance);
}

float atmosphere_sun_transmittance(float elevation_deg) {
    return atmosphere_sun_transmittance(elevation_deg, k_atmosphere);
}

float atmosphere_sky_illuminance_lux(float elevation_deg, const AmbientTable& table) {
    if (!std::isfinite(elevation_deg)) return 0.0F;
    // Geometric: the skylight spans decades across twilight (as the LUT's
    // own sampling, sample_sky_irradiance). A cooked row is never below
    // 1e-30 lux, so the logarithms are finite.
    const Bracket b = bracket(table, elevation_deg);
    const float lo = std::max(b.lo->sky_lux, 1e-30F);
    const float hi = std::max(b.hi->sky_lux, 1e-30F);
    return std::exp2(std::log2(lo) + b.t * (std::log2(hi) - std::log2(lo)));
}

float atmosphere_sky_illuminance_lux(float elevation_deg) {
    return atmosphere_sky_illuminance_lux(elevation_deg, k_atmosphere);
}

float estimate_ambient_illuminance_lux(const SunIllumination& sun, const AmbientTable& table) {
    float lux = k_night_sky_floor_lux;
    if (!std::isfinite(sun.elevation_deg)) return lux;
    const float sin_e = std::sin(sun.elevation_deg * std::numbers::pi_v<float> / 180.0F);
    const float normal_lux = std::max(sun.intensity_units, 0.0F) * core::photometry::k_nits_per_unit;
    if (sin_e > 0.0F) {
        const float t =
            sun.through_atmosphere ? atmosphere_sun_transmittance(sun.elevation_deg, table) : 1.0F;
        lux += normal_lux * t * sin_e;
    }
    if (sun.through_atmosphere) lux += atmosphere_sky_illuminance_lux(sun.elevation_deg, table);
    return lux;
}

float estimate_ambient_illuminance_lux(const SunIllumination& sun) {
    return estimate_ambient_illuminance_lux(sun, k_atmosphere);
}

} // namespace engine::renderer::photometry
