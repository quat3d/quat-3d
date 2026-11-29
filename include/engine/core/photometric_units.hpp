#pragma once

// The engine's photometric scale (ROADMAP R22.2.1), graphics-free so scene
// and asset code can convert authored units without depending on the
// renderer. engine/renderer/photometry.hpp re-exports these and documents
// the calibration (the sky-view LUT, exposure and metering built on it).
//
// Authored lights and emitters use photometric units, converted once to HDR
// units with k_nits_per_unit (the same scale as the sun and sky), as Unreal
// Engine's unit-aware light intensities and Frostbite do (Lagarde & de
// Rousiers, "Moving Frostbite to Physically Based Rendering", 2014,
// section 4.1).
//   - Luminance (emissive surfaces) in cd/m² (nits): units = nits / k.
//   - Luminous intensity in cd: a point light of I cd gives I / d² lux at d
//     metres, so its HDR intensity is I / k.
//   - Luminous power in lm: an isotropic point light of P lm has
//     I = P / (4 pi) cd (Lagarde 2014, eq. 15).

#include <algorithm>
#include <numbers>

namespace engine::core::photometry {

// Extra-atmospheric solar illuminance at 1 au (≈ 128 klux; R22.1's
// SkyState::sun_illuminance_lux varies ±3.4 % around it over the year).
inline constexpr float k_sun_reference_lux = 128000.0F;
// lighting.slang / ibl_bake_env.slang SKY_LUT_BRIGHTNESS.
inline constexpr float k_sky_lut_scale = 8.0F;
// cd/m² per HDR unit (and lux per unit of illuminance).
inline constexpr float k_nits_per_unit = k_sun_reference_lux / k_sky_lut_scale;

[[nodiscard]] constexpr float units_from_nits(float nits) {
    return std::max(nits, 0.0F) / k_nits_per_unit;
}
[[nodiscard]] constexpr float units_from_candela(float candela) {
    return std::max(candela, 0.0F) / k_nits_per_unit;
}
[[nodiscard]] constexpr float point_light_candela(float lumens) {
    return std::max(lumens, 0.0F) / (4.0F * std::numbers::pi_v<float>);
}
// The HDR intensity the renderer's point light takes for `lumens`.
[[nodiscard]] constexpr float point_light_units(float lumens) {
    return units_from_candela(point_light_candela(lumens));
}

} // namespace engine::core::photometry
