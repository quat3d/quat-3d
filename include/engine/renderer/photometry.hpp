#pragma once

// Photometric calibration of the renderer and the auto-exposure meter
// (ROADMAP R22.2.1). Graphics-free: the exposure shaders mirror these
// functions, and the tests check both against each other.
//
// One HDR unit of luminance is k_nits_per_unit cd/m². The sky-view LUT is
// computed for an extra-atmospheric sun of irradiance 1 and drawn × 8
// (lighting.slang SKY_LUT_BRIGHTNESS), so 8 units stand for the
// extra-atmospheric solar illuminance; everything in the sky (stars, Moon,
// ground) is placed on that one scale, from the lux SkyState reports.
//
// Exposure follows Lagarde & de Rousiers, "Moving Frostbite to Physically
// Based Rendering" (2014), section 5.1 (physical_camera.hpp): a luminance of
// 1.2 · 2^EV100 cd/m² maps to 1.0. HDR targets are *pre-exposed* (the same
// paper, and Unreal's PreExposure): every pass that writes light multiplies
// it by the frame's pre-exposure, the previous frame's exposure, so RGBA16F
// keeps its precision from 10⁻⁴ lux nights to 10⁵ lux noons.
//
// Auto exposure meters a 256-bin log2-luminance histogram (Opsenica 2019,
// the standard histogram metering of Unreal's eye adaptation): the mean
// log2 luminance of the pixels between two percentiles, smoothed over time
// in the log domain, and mapped to the display by an adaptive key —
// Krawczyk, Myszkowski & Seidel, "Lightness Perception in Tone Reproduction
// for High Dynamic Range Images" (Eurographics 2005), eq. 11:
//   key(L) = 1.03 - 2 / (2 + log10(L + 1)),  L in cd/m²,
// normalised to the user key at k_adaptive_key_reference_nits (middle grey
// under a clear-sky noon) so a sunlit scene keeps the configured key and
// every dimmer one is shown dimmer (a night stays a night).
//
// On top of it, an exposure compensation curve over the metered EV100, as
// Unreal's auto exposure has (the "Exposure Compensation Curve" of its
// post-process settings): Krawczyk's lightness model treats a 3 klux sunset
// as daylight (~0.2 EV under noon), but photographers expose golden hour
// and dusk under their average so the sky keeps its colour and lights
// glow; the ANSI exposure guide (ANSI PH2.7-1986) lists "sunsets and
// skylines" at EV100 12-14 against 15 for a sunlit scene. The curve applies
// `dusk_compensation_ev` between EV100 6 and 12.5 (the low sun to civil
// twilight), fading to 0 at 14.5 (daylight) and at 2 (deeper dusk, where
// Krawczyk's key darkens faster than the curve recedes, so the total still
// darkens monotonically with the scene).

#include <array>
#include <cstdint>
#include <numbers>
#include <span>

#include "engine/core/photometric_units.hpp"

namespace engine::renderer::photometry {

// The scale and the light/surface unit converters live in
// engine/core/photometric_units.hpp (graphics-free, for scene code).
using core::photometry::k_nits_per_unit;
using core::photometry::k_sky_lut_scale;
using core::photometry::k_sun_reference_lux;
using core::photometry::point_light_candela;
using core::photometry::point_light_units;
using core::photometry::units_from_candela;
using core::photometry::units_from_nits;

// Illuminance of a clear moonless night sky on the ground: integrated
// starlight, airglow and zodiacal light, ~10⁻³ lux (Jensen, Durand, Stark,
// Premože, Dorsey & Shirley, "A Physically-Based Night Sky Model",
// SIGGRAPH 2001). A constant floor until R22.2.4 models airglow and
// zodiacal light.
inline constexpr float k_night_sky_floor_lux = 1.0e-3F;

// Reflected-light meter calibration constant K (ISO 2720; Lagarde 2014).
inline constexpr float k_meter_calibration = 12.5F;

// EV100 that exposes a luminance of `nits` to middle grey (log2(L·S/K) with
// S = 100).
[[nodiscard]] float ev100_from_luminance(float nits);
// The linear exposure, in HDR units, of an EV100: k_nits_per_unit /
// (1.2 · 2^ev100).
[[nodiscard]] float exposure_from_ev100_units(float ev100);

// ---- Histogram metering ----------------------------------------------------
inline constexpr std::uint32_t k_histogram_bins = 256;
// log2(HDR units) covered by bins 1..255 (bin 0 holds black, NaN and
// anything below the range): 40 EV, from ~4·10⁻⁶ cd/m² to ~4·10⁶ cd/m².
inline constexpr float k_histogram_min_log2 = -32.0F;
inline constexpr float k_histogram_max_log2 = 8.0F;

// The bin (0..255) of a (true, not pre-exposed) luminance in HDR units.
[[nodiscard]] std::uint32_t histogram_bin(float luminance_units);
// The log2 luminance at the centre of bin `bin` (1..255).
[[nodiscard]] float histogram_bin_log2(std::uint32_t bin);

// Centre-weighted metering (a camera's centre-weighted average metering;
// Unreal's metering mask): each pixel's histogram weight is
// 1 - s + s * exp(-r^2 / (2 * 0.4^2)), r the distance from the frame's
// centre normalised so the corners are at 1 (uv in [0, 1]^2). s = 0 meters
// the frame evenly. The histogram stores weights in fixed point,
// k_metering_weight_one per full-weight pixel, lowered by
// metering_weight_one for frames so large that a bin holding every pixel
// would overflow its uint32.
inline constexpr float k_metering_weight_one = 256.0F;
// The fixed-point weight of a full-weight pixel for a width x height frame:
// the largest power of two <= k_metering_weight_one whose sum over every
// pixel fits a uint32 (256 up to 16.7 Mpx; 128 for 8K), at least 1.
[[nodiscard]] float metering_weight_one(std::uint32_t width, std::uint32_t height);
[[nodiscard]] float metering_weight(float u, float v, float strength);

struct MeteringParams {
    float low_percent  = 0.10F; // pixels darker than this fraction are ignored
    float high_percent = 0.90F; // pixels brighter than this fraction are ignored
    float weight_one   = k_metering_weight_one; // metering_weight_one of the frame
};
// Mean log2 luminance (HDR units) of the pixels between the two percentiles
// of the non-black bins; NaN when every pixel is black.
[[nodiscard]] float metered_log2(std::span<const std::uint32_t, k_histogram_bins> bins,
                                 const MeteringParams& params = {});

// When a frame holds nothing measurable (all black: the scene may be darker
// than the pre-exposure lets RGBA16F hold), exposure_average.slang jumps the
// adapted luminance this many EV below the darkest luminance the frame could
// have shown (seeded, it adapts toward that guess at the adaptation rate
// instead, so a fade to black does not end in a white flash); the EV100
// clamp bounds the climb.
inline constexpr float k_underexposed_step_ev = 4.0F;

// Exponential adaptation in the log domain: `previous` moved toward
// `target` with time constant `tau` over `dt` seconds.
[[nodiscard]] float adapt_log2(float previous, float target, float dt, float tau);

// Krawczyk et al. 2005's key value at a luminance in cd/m².
[[nodiscard]] float krawczyk_key(float nits);
// Middle grey (albedo 0.18) under a clear-sky noon's ~100 klux: the scene
// level the user key is defined at (~5 730 cd/m², EV100 ~15.5).
inline constexpr float k_adaptive_key_reference_nits =
    0.18F * 100000.0F / std::numbers::pi_v<float>;
// The key the adapted luminance maps to: `user_key` scaled by
// key(L) / key(reference), never above `user_key`; `user_key` itself when
// `adaptive` is off.
[[nodiscard]] float adaptive_key(float adapted_units, float user_key, bool adaptive);

// The dusk exposure compensation curve (see the header comment): EV100
// knots where the compensation starts, reaches `dusk_ev`, leaves it and
// ends, from dark to bright.
inline constexpr std::array<float, 4> k_dusk_curve_ev100 = {2.0F, 6.0F, 12.5F, 14.5F};
inline constexpr float k_default_dusk_compensation_ev = -0.75F;
// The compensation (EV, <= 0 for dusk_ev <= 0) for an adapted luminance.
[[nodiscard]] float dusk_compensation_ev(float adapted_units, float dusk_ev);

// The auto exposure (HDR units, before compensation_ev) of an adapted
// luminance: the adaptive key times the dusk curve over the luminance,
// clamped to the EV100 range [min_ev100, max_ev100].
[[nodiscard]] float auto_exposure(float adapted_units, float user_key, bool adaptive,
                                  float min_ev100, float max_ev100,
                                  float dusk_ev = k_default_dusk_compensation_ev);

} // namespace engine::renderer::photometry
