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
// normalised to the user key at k_adaptive_key_reference_nits so daylight
// scenes keep the configured key and dim scenes are shown dimmer (a night
// stays a night). The cap keeps lightness constancy by day: a forest or
// dark foliage under full sun meters at a few hundred cd/m² but is dark
// material under bright light, not a dim scene (#211).
//
// On top of it, an exposure compensation for golden hour and dusk, as
// Unreal's auto exposure biases exposure by a curve (the "Exposure
// Compensation Curve" of its post-process settings): Krawczyk's lightness
// model treats a 3 klux sunset as daylight (~0.2 EV under noon), but
// photographers expose the low sun under its average so the sky keeps its
// colour and lights glow; the ANSI exposure guide (ANSI PH2.7-1986) lists
// "sunsets and skylines" at EV100 12-14 against 15 for a sunlit scene. The
// curve runs over the light the scene is lit by, the ambient illuminance on
// open ground (ambient_illuminance.hpp: direct sun through the atmosphere
// plus skylight), not over the metered luminance: a forest in shade under a
// high sun meters like a sunset but is lit like noon (#211's cinematic), and
// an authored sun stronger than the reference one is lit like a day.
// `dusk_compensation_ev` applies in full from the reference sun's sunset to
// the end of civil twilight and fades, in log illuminance (EV), to 0 at the
// start of golden hour and early in nautical twilight
// (k_dusk_illuminance_lux).

#include <array>
#include <cstdint>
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
inline constexpr float k_adaptive_key_reference_nits = 1000.0F;
// The key the adapted luminance maps to: `user_key` scaled by
// key(L) / key(reference), never above `user_key`; `user_key` itself when
// `adaptive` is off.
[[nodiscard]] float adaptive_key(float adapted_units, float user_key, bool adaptive);

// The dusk compensation curve (see the header comment) over the ambient
// illuminance on open ground (lux; ambient_illuminance.hpp): where it starts
// below the night, reaches full weight, leaves it and ends toward the day.
// The knees are the illuminances of the reference sun (k_sun_reference_lux)
// through this atmosphere at the landmarks of the photographer's day, so the
// curve follows the light, not a scene:
//   - day side: 0 from the start of golden hour (sun +6 deg: ~7.8 klux,
//     incident EV100 11.6), full from sunset (sun 0 deg: ~1.0 klux, EV100 8.7);
//   - night side: full to the end of civil twilight (sun -6 deg: ~6.7 lux),
//     0 by ~0.87 lux (sun -8 deg; R27.4's sky irradiance, re-measured):
//     Krawczyk's key darkens faster than the curve recedes there, so the
//     total darkens monotonically (below ~-10 deg the key flattens toward its
//     floor and a slower fade would brighten the night).
// A world-clock sunset (sun_intensity 3, sun 2.5 deg: ~2.4 klux) gets ~0.6 of
// it. Incident EV100 = log2(E / 2.5) (ISO 2720, C = 250).
inline constexpr std::array<float, 4> k_dusk_illuminance_lux = {0.87F, 6.7F, 1000.0F, 7800.0F};
inline constexpr float k_default_dusk_compensation_ev = -0.75F;
// The curve's weight (0..1) at an ambient illuminance; 0 if not finite.
[[nodiscard]] float dusk_weight(float ambient_lux);

// The auto exposure (HDR units, before compensation_ev) of an adapted
// luminance: the adaptive key times 2^dusk_ev (the dusk compensation
// already weighted by dusk_weight), clamped to the EV100 range
// [min_ev100, max_ev100].
[[nodiscard]] float auto_exposure(float adapted_units, float user_key, bool adaptive,
                                  float min_ev100, float max_ev100, float dusk_ev = 0.0F);

} // namespace engine::renderer::photometry
