#pragma once

// Ambient illuminance estimate (#211, #225): the horizontal illuminance (lux)
// on open ground from the scene's sun and sky, on the CPU and deterministic,
// for decisions that follow the light rather than what a frame meters: the
// dusk exposure compensation (photometry::dusk_weight) and emitters that
// follow the ambient light (#225).
//
// It mirrors the ground lighting of lib/atmosphere.slang
// (ground_irradiance_from): the sun's direct light, through the
// atmosphere's transmittance when the procedural atmosphere draws the sky,
// times the sine of its elevation, plus the sky's irradiance, which the
// renderer draws at the reference sun (photometry::k_sun_reference_lux)
// whatever an authored light's intensity. Both come from a table cooked from
// the atmosphere's transmittance and sky-irradiance LUTs (luminance-weighted,
// Rec. 709), checked against the GPU LUTs by
// GpuAmbientIlluminance.TableMatchesTheAtmosphereLuts. The night-sky floor
// (photometry::k_night_sky_floor_lux) is added on top.
//
// The overloads without a table use the DEFAULT medium's (the `atmosphere`
// settings group's defaults, R27.4). The renderer passes the table its
// AtmospherePass cooks from the live LUTs (#271: a read-back after each
// bake, a frame or two late), so a tuned medium (Rayleigh, Mie, ozone,
// scale heights) is followed. Both describe open ground at the planet's
// surface: the dusk curve's knees are landmarks of the light on the ground,
// whatever the camera's altitude.

#include <array>
#include <limits>
#include <span>

#include <glm/glm.hpp>

namespace engine::renderer::photometry {

// The scene's sun as the renderer lights with it.
struct SunIllumination {
    // Elevation in degrees; NaN without a sun.
    float elevation_deg = std::numeric_limits<float>::quiet_NaN();
    // The directional light's intensity in HDR units (1 = 16 000 lux at
    // normal incidence, before the atmosphere).
    float intensity_units = 0.0F;
    // The procedural atmosphere attenuates the sun and draws the sky. False
    // for an HDRI environment (its sky irradiance is not estimated: only the
    // sun's direct light counts) or with no sky.
    bool through_atmosphere = false;
};

// One row of an ambient table: at a sun elevation, the luminance-weighted
// sun transmittance at ground level and the sky's horizontal illuminance
// (lux) for the reference sun.
struct AtmosphereSample {
    float elevation_deg;
    float sun_transmittance;
    float sky_lux;
};

// The table's elevations: 1 deg through twilight and the low sun, coarser
// toward the zenith (-10 .. 90 deg).
inline constexpr std::array<float, 26> k_ambient_table_elevations = {
    -10.0F, -9.0F, -8.0F, -7.0F, -6.0F, -5.0F, -4.0F, -3.0F, -2.0F, -1.0F, 0.0F, 1.0F, 2.0F,
    3.0F,   4.0F,  5.0F,  6.0F,  8.0F,  10.0F, 13.0F, 16.0F, 20.0F, 30.0F, 45.0F, 60.0F, 90.0F};

using AmbientTable = std::array<AtmosphereSample, k_ambient_table_elevations.size()>;

// The cooked table of the DEFAULT medium (k_atmosphere): the deterministic
// reference for tests and for callers without a renderer (#225).
[[nodiscard]] const AmbientTable& default_ambient_table();

// An ambient table cooked from an atmosphere's own LUTs (#271), sampled as
// lib/atmosphere.slang ground_irradiance_from samples them at ground level:
// `transmittance` is the transmittance LUT (AtmospherePass::
// transmittance_extent texels, row-major), `sky_irradiance` the sky
// irradiance LUT (sky_irradiance_extent texels). AtmospherePass cooks one
// from a read-back of its LUTs after every bake, so the estimate follows the
// `atmosphere` settings' medium; DISABLED_CookTable prints k_atmosphere
// with it. Empty or short spans give the default table.
[[nodiscard]] AmbientTable cook_ambient_table(std::span<const glm::vec4> transmittance,
                                              std::span<const glm::vec4> sky_irradiance);

// The atmosphere's transmittance (0..1) toward a sun at `elevation_deg`, at
// ground level; 0 below the horizon.
[[nodiscard]] float atmosphere_sun_transmittance(float elevation_deg);
[[nodiscard]] float atmosphere_sun_transmittance(float elevation_deg, const AmbientTable& table);
// The sky's horizontal illuminance (lux) for the reference sun at
// `elevation_deg` (the -10 deg value below -10 deg).
[[nodiscard]] float atmosphere_sky_illuminance_lux(float elevation_deg);
[[nodiscard]] float atmosphere_sky_illuminance_lux(float elevation_deg, const AmbientTable& table);
// The horizontal illuminance (lux) on open ground: direct sun + sky + the
// night-sky floor. Without a table, the default medium's.
[[nodiscard]] float estimate_ambient_illuminance_lux(const SunIllumination& sun);
[[nodiscard]] float estimate_ambient_illuminance_lux(const SunIllumination& sun,
                                                     const AmbientTable& table);

} // namespace engine::renderer::photometry
