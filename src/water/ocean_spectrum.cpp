// Ocean spectrum CPU reference (ROADMAP R16.1). See ocean_spectrum.hpp for
// the model and its sources; assets/shaders/lib/ocean_spectrum.slang mirrors
// every function here operation for operation.

#include "engine/water/ocean_spectrum.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/core/pcg.hpp"
#include "geometry/det_math.hpp"

namespace engine::water {

namespace {

namespace det = geometry::det;

// Transcendentals through the deterministic kernels (bit-identical on every
// platform; libm differs between glibc, MSVC and Apple), in double, rounded
// to float. +, -, *, / and sqrt are IEEE-exact everywhere, and the module
// builds without FP contraction (CMakeLists.txt).
float dexp(float x) { return static_cast<float>(det::exp(x)); }
float dlog(float x) { return static_cast<float>(det::log(x)); }
float dpow(float x, float y) { return static_cast<float>(det::pow(x, y)); }
float dtanh(float x) { return static_cast<float>(det::tanh(x)); }
float dcos(float x) { return static_cast<float>(det::cos(x)); }
float dsin(float x) { return static_cast<float>(det::sin(x)); }

constexpr float k_pi = std::numbers::pi_v<float>;

bool is_power_of_two(std::uint32_t n) { return n != 0 && (n & (n - 1)) == 0; }

// The signed frequency index of FFT bin i (n = i below N/2, i - N above).
int signed_index(std::uint32_t i, std::uint32_t n) {
    return static_cast<int>(i) - (i >= n / 2 ? static_cast<int>(n) : 0);
}

float safe_wind(float u) { return std::max(u, 0.1F); }

// A sea stops growing once it is fully developed (Pierson & Moskowitz 1964:
// w_p U / g = 0.855). JONSWAP's fetch laws reach that at the dimensionless
// fetch g F / U^2 = (22 / 0.855)^3 ~ 17000; longer fetches change nothing.
constexpr float k_fully_developed_fetch = 17000.0F;
float safe_fetch(float f, float u) {
    return std::clamp(f, 100.0F, std::max(k_fully_developed_fetch * u * u / k_gravity, 100.0F));
}

} // namespace

bool valid_layout(const OceanCascadeLayout& layout) {
    if (!is_power_of_two(layout.resolution) || layout.resolution < k_ocean_min_resolution ||
        layout.resolution > k_ocean_max_resolution) {
        return false;
    }
    for (int c = 0; c < k_ocean_cascades; ++c) {
        const float l = layout.patch_m[static_cast<std::size_t>(c)];
        if (!(l > 0.0F) || !std::isfinite(l)) return false;
        if (c > 0 && !(l < layout.patch_m[static_cast<std::size_t>(c - 1)])) return false;
        // The band must end below the cascade's own Nyquist limit.
        const WaveBand band = cascade_band(layout, c);
        if (band.k_max > k_pi * static_cast<float>(layout.resolution) / l) return false;
    }
    return true;
}

WaveBand cascade_band(const OceanCascadeLayout& layout, int c) {
    const auto at = [&](int i) { return layout.patch_m[static_cast<std::size_t>(i)]; };
    WaveBand band;
    band.k_min = c == 0 ? 0.0F : 2.0F * k_pi * k_ocean_band_waves / at(c);
    band.k_max = c + 1 < k_ocean_cascades
                     ? 2.0F * k_pi * k_ocean_band_waves / at(c + 1)
                     : k_pi * static_cast<float>(layout.resolution) / at(c);
    return band;
}

float jonswap_peak_omega(float wind_speed, float fetch_m) {
    const float u = safe_wind(wind_speed);
    const float f = safe_fetch(fetch_m, u);
    return 22.0F * static_cast<float>(det::cbrt(k_gravity * k_gravity / (u * f)));
}

float jonswap_alpha(float wind_speed, float fetch_m) {
    const float u = safe_wind(wind_speed);
    const float f = safe_fetch(fetch_m, u);
    return 0.076F * dpow(u * u / (f * k_gravity), 0.22F);
}

float tma_attenuation(float omega, float depth_m) {
    const float wh = omega * std::sqrt(std::max(depth_m, 0.01F) / k_gravity);
    if (wh <= 1.0F) return 0.5F * wh * wh;
    if (wh < 2.0F) {
        const float t = 2.0F - wh;
        return 1.0F - 0.5F * t * t;
    }
    return 1.0F;
}

float jonswap(const OceanSpectrumParams& p, float omega) {
    if (!(omega > 0.0F)) return 0.0F;
    const float wp = jonswap_peak_omega(p.wind_speed, p.fetch_m);
    const float alpha = jonswap_alpha(p.wind_speed, p.fetch_m);
    const float sigma = omega <= wp ? 0.07F : 0.09F;
    const float d = (omega - wp) / (sigma * wp);
    const float r = dexp(-0.5F * d * d);
    const float ratio = wp / omega;
    const float ratio2 = ratio * ratio;
    const float omega2 = omega * omega;
    const float s = alpha * k_gravity * k_gravity / (omega2 * omega2 * omega) *
                    dexp(-1.25F * ratio2 * ratio2) *
                    dpow(std::max(p.peak_enhancement, 1.0F), r);
    return s * tma_attenuation(omega, p.depth_m);
}

float log_gamma(float x) {
    // Shift to x >= 7, then Stirling's series (error < 1e-7 there).
    float shift = 0.0F;
    while (x < 7.0F) {
        shift += dlog(x);
        x += 1.0F;
    }
    const float inv = 1.0F / x;
    const float inv2 = inv * inv;
    const float series = inv * (1.0F / 12.0F - inv2 * (1.0F / 360.0F - inv2 * (1.0F / 1260.0F)));
    return (x - 0.5F) * dlog(x) - x + 0.91893853320467274F + series - shift;
}

float directional_spread(const OceanSpectrumParams& p, float omega, float theta) {
    const float wp = jonswap_peak_omega(p.wind_speed, p.fetch_m);
    const float ratio = omega / wp;
    // Hasselmann et al. 1980 spreading exponent (Horvath eq. 43), plus the
    // swell term of Horvath eq. 45.
    float s = 0.0F;
    if (omega <= wp) {
        s = 6.97F * dpow(ratio, 4.06F);
    } else {
        const float mu = -2.33F - 1.45F * (safe_wind(p.wind_speed) * wp / k_gravity - 1.17F);
        s = 9.77F * dpow(ratio, mu);
    }
    const float swell = std::clamp(p.swell, 0.0F, 1.0F);
    s += 16.0F * dtanh(wp / std::max(omega, 1e-4F)) * swell * swell;
    s = std::clamp(s, 0.01F, 200.0F);
    // Q(s) = 2^(2s-1) / pi * Gamma(s+1)^2 / Gamma(2s+1), normalising
    // |cos(theta/2)|^(2s) over (-pi, pi].
    const float log_q = (2.0F * s - 1.0F) * 0.69314718055994531F - 1.1447298858494002F +
                        2.0F * log_gamma(s + 1.0F) - log_gamma(2.0F * s + 1.0F);
    const float c = std::abs(dcos(0.5F * theta));
    if (c <= 0.0F) return 0.0F;
    return dexp(log_q + 2.0F * s * dlog(c));
}

float dispersion(float k, float depth_m) {
    return std::sqrt(k_gravity * k * dtanh(std::min(k * depth_m, 20.0F)));
}

float dispersion_derivative(float k, float depth_m) {
    const float kh = std::min(k * depth_m, 20.0F);
    const float th = dtanh(kh);
    const float omega = std::sqrt(k_gravity * k * th);
    const float sech2 = 1.0F - th * th;
    return k_gravity * (th + kh * sech2) / (2.0F * std::max(omega, 1e-6F));
}

float spectrum_k(const OceanSpectrumParams& p, glm::vec2 k) {
    const float kl = std::sqrt(k.x * k.x + k.y * k.y);
    if (kl < 1e-6F) return 0.0F;
    const float omega = dispersion(kl, p.depth_m);
    const glm::vec2 w = p.wind_direction;
    const float theta = static_cast<float>(det::atan2(w.x * k.y - w.y * k.x, w.x * k.x + w.y * k.y));
    return jonswap(p, omega) * directional_spread(p, omega, theta) *
           dispersion_derivative(kl, p.depth_m) / kl;
}

glm::vec2 gaussian_pair(std::uint32_t seed, int c, std::uint32_t i, std::uint32_t j) {
    const glm::uvec3 h = core::pcg3d(
        glm::uvec3(i, j, seed * static_cast<std::uint32_t>(k_ocean_cascades) +
                             static_cast<std::uint32_t>(c)));
    const float u1 = 1.0F - core::unit_float(h.x); // (0, 1]
    const float u2 = core::unit_float(h.y);
    const float r = std::sqrt(-2.0F * dlog(u1));
    const float a = 2.0F * k_pi * u2;
    return {r * dcos(a), r * dsin(a)};
}

float quantised_frequency_steps(float k, float depth_m) {
    const float step = static_cast<float>(2.0 * std::numbers::pi / k_ocean_repeat_s);
    return std::floor(dispersion(k, depth_m) / step);
}

CascadeSpectrum build_cascade_spectrum(const OceanSpectrumParams& p,
                                       const OceanCascadeLayout& layout, int c) {
    CascadeSpectrum out;
    const std::uint32_t n = layout.resolution;
    out.resolution = n;
    out.patch_m = layout.patch_m[static_cast<std::size_t>(c)];
    out.h0.assign(static_cast<std::size_t>(n) * n, glm::vec2(0.0F));
    out.omega_steps.assign(static_cast<std::size_t>(n) * n, 0.0F);
    const WaveBand band = cascade_band(layout, c);
    const float dk = 2.0F * k_pi / out.patch_m;
    OceanSpectrumParams sp = p;
    const float wl = glm::length(p.wind_direction);
    sp.wind_direction = wl > 1e-6F ? p.wind_direction / wl : glm::vec2(1.0F, 0.0F);
    const float scale = std::max(p.amplitude_scale, 0.0F);
    std::vector<std::uint8_t> column_used(n, 0);
    for (std::uint32_t j = 0; j < n; ++j) {
        for (std::uint32_t i = 0; i < n; ++i) {
            const int sn = signed_index(i, n);
            const int sm = signed_index(j, n);
            const std::size_t idx = static_cast<std::size_t>(j) * n + i;
            // The Nyquist row and column stay empty (their mirror is themselves).
            if (sn == -static_cast<int>(n / 2) || sm == -static_cast<int>(n / 2)) continue;
            const glm::vec2 k(static_cast<float>(sn) * dk, static_cast<float>(sm) * dk);
            const float kl = std::sqrt(k.x * k.x + k.y * k.y);
            if (kl < band.k_min || kl >= band.k_max || kl <= 0.0F) continue;
            const float amp = std::sqrt(spectrum_k(sp, k) * dk * dk) * 0.5F * scale;
            out.h0[idx] = gaussian_pair(p.seed, c, i, j) * amp;
            out.omega_steps[idx] = quantised_frequency_steps(kl, sp.depth_m);
            // In band: the band is symmetric in k, so the set holds every mirror.
            out.active_bins.push_back(static_cast<std::uint32_t>(idx));
            column_used[i] = 1;
        }
    }
    for (std::uint32_t i = 0; i < n; ++i) {
        if (column_used[i] != 0) out.active_columns.push_back(i);
    }
    // Velocity-variance-weighted mean |k| (R16.3; Airy's e^{kz} per band).
    // w^2 is proportional to the frequency steps squared; double sums in bin
    // order, so every platform gets the same value.
    double weighted_k = 0.0;
    double weight = 0.0;
    for (const std::uint32_t idx : out.active_bins) {
        const glm::vec2 h = out.h0[idx];
        const double steps = out.omega_steps[idx];
        const double w = (static_cast<double>(h.x) * h.x + static_cast<double>(h.y) * h.y) * steps * steps;
        const int sn = signed_index(idx % n, n);
        const int sm = signed_index(idx / n, n);
        const double kl = std::sqrt(static_cast<double>(sn) * sn + static_cast<double>(sm) * sm) * dk;
        weighted_k += w * kl;
        weight += w;
    }
    out.velocity_k = weight > 0.0 ? static_cast<float>(weighted_k / weight) : 0.0F;
    return out;
}

float significant_height(const OceanSpectrumParams& p) {
    const float wp = jonswap_peak_omega(p.wind_speed, p.fetch_m);
    constexpr int n = 512; // even
    const double a = det::log(0.2 * wp);
    const double b = det::log(12.0 * wp);
    const double h = (b - a) / n;
    double sum = 0.0;
    for (int i = 0; i <= n; ++i) {
        const double o = det::exp(a + i * h);
        const double f = static_cast<double>(jonswap(p, static_cast<float>(o))) * o; // d omega = omega d ln omega
        sum += f * (i == 0 || i == n ? 1.0 : (i % 2 == 1 ? 4.0 : 2.0));
    }
    return static_cast<float>(4.0 * std::sqrt(sum * h / 3.0)) * std::max(p.amplitude_scale, 0.0F);
}

float discrete_significant_height(std::span<const CascadeSpectrum> cascades) {
    double variance = 0.0;
    for (const CascadeSpectrum& c : cascades) {
        for (const glm::vec2& h : c.h0) {
            variance += 2.0 * (static_cast<double>(h.x) * h.x + static_cast<double>(h.y) * h.y);
        }
    }
    return static_cast<float>(4.0 * std::sqrt(variance));
}

} // namespace engine::water
