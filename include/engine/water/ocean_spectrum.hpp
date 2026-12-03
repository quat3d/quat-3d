#pragma once

// Ocean wave spectrum (ROADMAP R16.1) — the CPU reference of the spectrum the
// renderer's ocean_spectrum.slang builds on the GPU.
//
// The sea surface is a sum of linear waves whose amplitudes are drawn from a
// directional energy spectrum (Tessendorf 2001, "Simulating Ocean Water",
// SIGGRAPH course notes). The spectrum follows Horvath 2015 ("Empirical
// directional wave spectra for computer graphics", DigiPro):
//
//   frequency   JONSWAP (Hasselmann et al. 1973) with Horvath's fetch-limited
//               alpha and peak frequency (the fetch capped where the sea is
//               fully developed, Pierson & Moskowitz 1964), and the TMA
//               shallow-water
//               correction (Kitaigorodskii depth attenuation, Horvath eq. 30);
//   direction   the Hasselmann et al. 1980 cos^2s(theta / 2) spreading, with
//               Horvath's swell term (s += 16 tanh(w_p / w) swell^2, eq. 45)
//               that narrows the long-crested low frequencies;
//   dispersion  finite-depth gravity waves, w = sqrt(g k tanh(k h)), with
//               frequencies quantised to a repeat period (Tessendorf 4.4) so
//               the animation is exactly periodic and the GPU can carry the
//               phase in float precision forever.
//
// The surface is split into k_ocean_cascades periodic patches of decreasing
// size, each band-limited to the wavenumbers the next cascade does not cover
// (no energy is counted twice). Every cascade holds N x N bins; bin (i, j)
// has the wave vector 2 pi (n, m) / L with n = i for i < N/2 and i - N above
// (FFT order), and the Nyquist row and column are left empty so the field is
// exactly Hermitian.
//
// Random amplitudes come from engine::core::pcg3d (identical in Slang), fed to
// Box-Muller: the CPU and the GPU build the same spectrum bin for bin.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

namespace engine::water {

inline constexpr int   k_ocean_cascades = 3;
inline constexpr float k_gravity = 9.81F;
// The quantisation period of the dispersion relation (Tessendorf 4.4): the
// surface repeats exactly every k_ocean_repeat_s seconds.
inline constexpr double k_ocean_repeat_s = 256.0;
// A cascade covers wavenumbers up to (k_ocean_band_waves) waves per patch of
// the next, smaller cascade; above that, the next cascade takes over.
inline constexpr float k_ocean_band_waves = 6.0F;
inline constexpr std::uint32_t k_ocean_min_resolution = 32;
inline constexpr std::uint32_t k_ocean_max_resolution = 256;

// The sea state: what shapes the spectrum. All lengths in metres.
struct OceanSpectrumParams {
    float     wind_speed = 10.0F;            // m/s at 10 m above the sea
    glm::vec2 wind_direction{1.0F, 0.0F};    // unit heading the wind blows toward (XZ)
    float     fetch_m = 100000.0F;           // distance the wind has blown over open water
    float     depth_m = 1000.0F;             // water depth (TMA correction; deep above ~ L/2)
    float     peak_enhancement = 3.3F;       // JONSWAP gamma
    float     swell = 0.0F;                  // 0 wind sea .. 1 long-crested swell
    float     amplitude_scale = 1.0F;        // artistic multiplier on the elevation
    std::uint32_t seed = 1;
};

// The discretisation: how many cascades, their patch sizes and resolution.
struct OceanCascadeLayout {
    std::uint32_t resolution = 256;                        // N, a power of two
    std::array<float, k_ocean_cascades> patch_m{500.0F, 85.0F, 15.0F};
};

// Wavenumber band [k_min, k_max) of cascade `c` (rad/m). The first cascade
// starts at 0; the last stops at its Nyquist limit.
struct WaveBand {
    float k_min = 0.0F;
    float k_max = 0.0F;
};
[[nodiscard]] WaveBand cascade_band(const OceanCascadeLayout& layout, int c);

// ---- the 1D and directional spectra (exposed for tests) ----

// JONSWAP peak angular frequency (rad/s) and Phillips-type alpha (Horvath
// eqs. 28, 29) for a wind speed and fetch.
[[nodiscard]] float jonswap_peak_omega(float wind_speed, float fetch_m);
[[nodiscard]] float jonswap_alpha(float wind_speed, float fetch_m);
// S(omega) in m^2 s / rad (variance per angular frequency), TMA-corrected for
// `depth_m`. Zero for omega <= 0.
[[nodiscard]] float jonswap(const OceanSpectrumParams& p, float omega);
// Kitaigorodskii depth attenuation (TMA), in [0, 1].
[[nodiscard]] float tma_attenuation(float omega, float depth_m);
// Directional spreading D(omega, theta), theta relative to the wind heading;
// integrates to 1 over (-pi, pi].
[[nodiscard]] float directional_spread(const OceanSpectrumParams& p, float omega, float theta);
// Finite-depth dispersion and its derivative.
[[nodiscard]] float dispersion(float k, float depth_m);
[[nodiscard]] float dispersion_derivative(float k, float depth_m);
// ln Gamma(x) for x > 0 (Stirling series with a shift; matches the Slang copy).
[[nodiscard]] float log_gamma(float x);

// Variance (m^2) of the elevation per unit wave-vector area at k = (kx, kz):
// S(omega) D(omega, theta) (d omega / d k) / k.
[[nodiscard]] float spectrum_k(const OceanSpectrumParams& p, glm::vec2 k);

// The two standard normal deviates of bin (i, j) of cascade `c`.
[[nodiscard]] glm::vec2 gaussian_pair(std::uint32_t seed, int c, std::uint32_t i, std::uint32_t j);

// The quantised angular frequency of a wave number, as an integer multiple of
// 2 pi / k_ocean_repeat_s (stored as float: exact below 2^24).
[[nodiscard]] float quantised_frequency_steps(float k, float depth_m);

// One cascade's initial spectrum, N x N bins in FFT order (row j, column i):
// h0(k) = (xi_r + i xi_i) sqrt(S(k) dk^2) / 2 (Tessendorf eq. 25, scaled so
// h0(k) and h0(-k) together carry the bin's variance S(k) dk^2) and the
// frequency step count of each bin.
struct CascadeSpectrum {
    std::uint32_t resolution = 0;
    float         patch_m = 0.0F;
    std::vector<glm::vec2> h0;      // complex amplitude, metres
    std::vector<float>     omega_steps;
    // Bins with a non-zero amplitude (row-major indices) and the columns
    // (kx indices) holding any: the CPU reference skips everything else.
    std::vector<std::uint32_t> active_bins;
    std::vector<std::uint32_t> active_columns;
    // The cascade's representative wavenumber for the orbital velocity's
    // decay with depth, e^{-k depth} (R16.3): the mean |k| weighted by each
    // bin's velocity variance |h0|^2 w^2. 0 for an empty cascade.
    float velocity_k = 0.0F;
};

[[nodiscard]] CascadeSpectrum build_cascade_spectrum(const OceanSpectrumParams& p,
                                                     const OceanCascadeLayout& layout, int c);

// Significant wave height (4 sqrt(m0)) of the continuous sea state: the
// integral of the TMA-corrected JONSWAP spectrum (Simpson's rule on a log
// frequency grid around the peak), times amplitude_scale.
[[nodiscard]] float significant_height(const OceanSpectrumParams& p);

// Significant wave height (4 sqrt(variance)) of the discretised spectrum, all
// cascades together: what the GPU surface actually carries.
[[nodiscard]] float discrete_significant_height(std::span<const CascadeSpectrum> cascades);

[[nodiscard]] bool valid_layout(const OceanCascadeLayout& layout);

} // namespace engine::water
