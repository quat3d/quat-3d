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
// The table is the DEFAULT medium (the `atmosphere` settings group's
// defaults, R27.4) seen from ground level. A tuned medium (Rayleigh, Mie,
// ozone, scale heights) or a raised origin or camera changes the real sky
// and ground illuminance, which this estimate does not follow: a scene such
// as vista_haze (mie_density 1.6, 2.8 km up) is dusk-weighted from the
// default curve. Issue #271 evaluates it from the live LUTs instead.

#include <limits>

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

// The atmosphere's transmittance (0..1) toward a sun at `elevation_deg`, at
// ground level; 0 below the horizon.
[[nodiscard]] float atmosphere_sun_transmittance(float elevation_deg);
// The sky's horizontal illuminance (lux) for the reference sun at
// `elevation_deg` (the -10 deg value below -10 deg).
[[nodiscard]] float atmosphere_sky_illuminance_lux(float elevation_deg);
// The horizontal illuminance (lux) on open ground: direct sun + sky + the
// night-sky floor.
[[nodiscard]] float estimate_ambient_illuminance_lux(const SunIllumination& sun);

} // namespace engine::renderer::photometry
