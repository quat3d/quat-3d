// Ocean surface CPU reference (ROADMAP R16.1): time evolution, the packed
// inverse FFTs and the queries physics uses. assets/shaders/ocean_fft.slang
// evolves and transforms the same spectra on the GPU.

#include "engine/water/ocean_reference.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "geometry/det_math.hpp"

namespace engine::water {

namespace {

using Complex = std::complex<float>;

int wrap(int i, int n) {
    const int m = i % n;
    return m < 0 ? m + n : m;
}

// Texel index (in [0, n)) of the integer-valued float `f`, wrapped with
// period n in floating point so no out-of-range float ever reaches an int
// conversion (|f| >= 2^31 is undefined behaviour there; #356). n is a power
// of two, so f / n, its floor and n * floor are exact and the result equals
// the integer wrap for every in-range f. A non-finite f gives 0.
std::uint32_t wrap_texel(float f, std::uint32_t n) {
    const auto nf = static_cast<float>(n);
    float w = f - nf * std::floor(f / nf);
    if (w >= nf) w -= nf; // rounding at huge |f| (never for a power-of-two n)
    if (!(w >= 0.0F && w < nf)) return 0;
    return static_cast<std::uint32_t>(w);
}

// Texel coordinate of world position x: x * scale, finite whenever x is.
// When the product overflows a float (|x| near FLT_MAX), the coordinate is
// wrapped by the period n in double first; only its position within the
// period matters.
float texel_coord(float x, float scale, std::uint32_t n) {
    const float u = x * scale;
    if (std::isfinite(u) || !std::isfinite(x)) return u;
    return static_cast<float>(std::fmod(static_cast<double>(x) * static_cast<double>(scale), static_cast<double>(n)));
}

} // namespace

float ocean_time_fraction(double time_s) {
    const double t = time_s / k_ocean_repeat_s;
    return static_cast<float>(t - std::floor(t));
}

bool same_surface(const OceanSurfaceParams& a, const OceanSurfaceParams& b) {
    const OceanSpectrumParams& x = a.spectrum;
    const OceanSpectrumParams& y = b.spectrum;
    return x.wind_speed == y.wind_speed && x.wind_direction == y.wind_direction &&
           x.fetch_m == y.fetch_m && x.depth_m == y.depth_m &&
           x.peak_enhancement == y.peak_enhancement && x.swell == y.swell &&
           x.amplitude_scale == y.amplitude_scale && x.seed == y.seed &&
           a.layout.resolution == b.layout.resolution && a.layout.patch_m == b.layout.patch_m &&
           a.choppiness == b.choppiness;
}

bool OceanReference::configure(const OceanSurfaceParams& params) {
    if (!valid_layout(params.layout)) {
        spectra_.clear();
        return false;
    }
    if (configured() && same_surface(params, params_)) return true;
    params_ = params;
    spectra_.clear();
    spectra_.reserve(k_ocean_cascades);
    for (int c = 0; c < k_ocean_cascades; ++c) {
        spectra_.push_back(build_cascade_spectrum(params.spectrum, params.layout, c));
    }
    return true;
}

void OceanReference::evaluate(int c, double time_s, CascadeField& out) const {
    out.prepare(*this, c, time_s);
    out.resolve_all();
}

void CascadeField::prepare(const OceanReference& ref, int c, double time_s, bool velocity) {
    const CascadeSpectrum& s = ref.spectra()[static_cast<std::size_t>(c)];
    spectrum_ = &s;
    resolution_ = s.resolution;
    patch_m_ = s.patch_m;
    choppiness_ = ref.params().choppiness;
    const std::uint32_t n = s.resolution;
    const auto in = static_cast<int>(n);
    const std::size_t columns = s.active_columns.size();
    columns_a_.assign(columns * n, Complex(0.0F, 0.0F));
    columns_b_.assign(columns * n, Complex(0.0F, 0.0F));
    velocity_ = velocity;
    velocity_k_ = s.velocity_k;
    columns_c_.assign(velocity ? columns * n : 0, Complex(0.0F, 0.0F));
    columns_d_.assign(velocity ? columns * n : 0, Complex(0.0F, 0.0F));
    // Column i of the grid -> its slot among the active columns.
    std::vector<std::uint32_t> slot(n, 0);
    for (std::size_t k = 0; k < columns; ++k) slot[s.active_columns[k]] = static_cast<std::uint32_t>(k);

    const float tau = ocean_time_fraction(time_s);
    const float two_pi = 2.0F * std::numbers::pi_v<float>;
    const float dk = two_pi / s.patch_m;
    for (const std::uint32_t idx : s.active_bins) {
        const std::uint32_t i = idx % n;
        const std::uint32_t j = idx / n;
        const std::size_t mirror = static_cast<std::size_t>(wrap(-static_cast<int>(j), in)) * n +
                                   static_cast<std::size_t>(wrap(-static_cast<int>(i), in));
        const float cycles = s.omega_steps[idx] * tau;
        const float phase = two_pi * (cycles - std::floor(cycles));
        // e^{-i w t}: the waves travel along k (downwind). Deterministic
        // sincos: the same bits on every platform (det_math.hpp).
        double ds = 0.0;
        double dc = 0.0;
        geometry::det::sincos(phase, ds, dc);
        const auto cp = static_cast<float>(dc);
        const auto sp = -static_cast<float>(ds);
        const glm::vec2 h0 = s.h0[idx];
        const glm::vec2 hm = s.h0[mirror];
        // h0 e^{-i w t} + conj(h0(-k)) e^{i w t}
        const float hr = h0.x * cp - h0.y * sp + hm.x * cp - hm.y * sp;
        const float hi = h0.x * sp + h0.y * cp - hm.x * sp - hm.y * cp;
        const int sn = static_cast<int>(i) - (i >= n / 2 ? in : 0);
        const int sm = static_cast<int>(j) - (j >= n / 2 ? in : 0);
        const float kx = static_cast<float>(sn) * dk;
        const float kz = static_cast<float>(sm) * dk;
        const float inv_k = 1.0F / std::sqrt(kx * kx + kz * kz);
        const std::size_t at = static_cast<std::size_t>(slot[i]) * n + j;
        // D = i k_hat h: i (hr + i hi) = -hi + i hr. Packed: h + i Dx and Dz.
        const auto pack = [&](float re, float im, std::vector<Complex>& a, std::vector<Complex>& b) {
            const float dxr = -kx * inv_k * im;
            const float dxi = kx * inv_k * re;
            const float dzr = -kz * inv_k * im;
            const float dzi = kz * inv_k * re;
            a[at] = Complex(re - dxi, im + dxr);
            b[at] = Complex(dzr, dzi);
        };
        pack(hr, hi, columns_a_, columns_b_);
        if (velocity) {
            // d/dt h = -i w (A - B), with A = h0 e^{-i w t} and B = conj(h0(-k))
            // e^{i w t} (hr + i hi = A + B); -i (x + i y) = y - i x.
            const float ar = h0.x * cp - h0.y * sp;
            const float ai = h0.x * sp + h0.y * cp;
            const float br = hm.x * cp - hm.y * sp;
            const float bi = -hm.x * sp - hm.y * cp;
            const float w = two_pi * s.omega_steps[idx] / static_cast<float>(k_ocean_repeat_s);
            pack(w * (ai - bi), -w * (ar - br), columns_c_, columns_d_);
        }
    }
    if (twiddles_.size() != n / 2) twiddles_ = fft_twiddles(n);
    for (std::size_t k = 0; k < columns; ++k) {
        inverse_fft_1d(std::span(columns_a_).subspan(k * n, n), twiddles_);
        inverse_fft_1d(std::span(columns_b_).subspan(k * n, n), twiddles_);
        if (velocity) {
            inverse_fft_1d(std::span(columns_c_).subspan(k * n, n), twiddles_);
            inverse_fft_1d(std::span(columns_d_).subspan(k * n, n), twiddles_);
        }
    }
    displacement_.assign(static_cast<std::size_t>(n) * n, glm::vec3(0.0F));
    velocity_field_.assign(velocity ? static_cast<std::size_t>(n) * n : 0, glm::vec3(0.0F));
    row_ready_.assign(n, 0);
    rows_resolved_ = 0;
}

void CascadeField::resolve_row(std::uint32_t j) {
    const std::uint32_t n = resolution_;
    std::vector<Complex>& a = row_a_;
    std::vector<Complex>& b = row_b_;
    a.assign(n, Complex(0.0F, 0.0F));
    b.assign(n, Complex(0.0F, 0.0F));
    const auto& cols = spectrum_->active_columns;
    for (std::size_t k = 0; k < cols.size(); ++k) {
        a[cols[k]] = columns_a_[k * n + j];
        b[cols[k]] = columns_b_[k * n + j];
    }
    inverse_fft_1d(a, twiddles_);
    inverse_fft_1d(b, twiddles_);
    glm::vec3* row = displacement_.data() + static_cast<std::size_t>(j) * n;
    for (std::uint32_t i = 0; i < n; ++i) {
        row[i] = glm::vec3(choppiness_ * a[i].imag(), a[i].real(), choppiness_ * b[i].real());
    }
    if (velocity_) {
        a.assign(n, Complex(0.0F, 0.0F));
        b.assign(n, Complex(0.0F, 0.0F));
        for (std::size_t k = 0; k < cols.size(); ++k) {
            a[cols[k]] = columns_c_[k * n + j];
            b[cols[k]] = columns_d_[k * n + j];
        }
        inverse_fft_1d(a, twiddles_);
        inverse_fft_1d(b, twiddles_);
        glm::vec3* vrow = velocity_field_.data() + static_cast<std::size_t>(j) * n;
        for (std::uint32_t i = 0; i < n; ++i) {
            vrow[i] = glm::vec3(choppiness_ * a[i].imag(), a[i].real(), choppiness_ * b[i].real());
        }
    }
    row_ready_[j] = 1;
    ++rows_resolved_;
}

void CascadeField::resolve_all() {
    for (std::uint32_t j = 0; j < resolution_; ++j) {
        if (row_ready_[j] == 0) resolve_row(j);
    }
}

void CascadeField::resolve_rows(float z_min, float z_max) {
    const float scale = static_cast<float>(resolution_) / patch_m_;
    const float first = std::floor(z_min * scale);
    const float last = std::floor(z_max * scale) + 1.0F; // bilinear reads j + 1
    if (!(last - first + 1.0F < static_cast<float>(resolution_))) {
        resolve_all();
        return;
    }
    if (!(last >= first)) return; // an empty span (z_max < z_min)
    // last - first is a small whole number here (the span is under one
    // period), so the rows are counted from the wrapped first row: no world
    // coordinate is converted to int.
    const std::uint32_t start = wrap_texel(first, resolution_);
    const auto count = static_cast<std::uint32_t>(last - first) + 1U;
    for (std::uint32_t k = 0; k < count; ++k) {
        const std::uint32_t row = (start + k) % resolution_;
        if (row_ready_[row] == 0) resolve_row(row);
    }
}

glm::vec3 CascadeField::texel(std::uint32_t i, std::uint32_t j) {
    if (row_ready_[j] == 0) resolve_row(j);
    return displacement_[static_cast<std::size_t>(j) * resolution_ + i];
}

glm::vec3 CascadeField::velocity_texel(std::uint32_t i, std::uint32_t j) {
    if (!velocity_) return glm::vec3(0.0F);
    if (row_ready_[j] == 0) resolve_row(j);
    return velocity_field_[static_cast<std::size_t>(j) * resolution_ + i];
}

glm::vec3 CascadeField::sample_velocity(glm::vec2 xz) {
    if (!velocity_) return glm::vec3(0.0F);
    const float scale = static_cast<float>(resolution_) / patch_m_;
    const float u = texel_coord(xz.x, scale, resolution_);
    const float v = texel_coord(xz.y, scale, resolution_);
    const float fu = std::floor(u);
    const float fv = std::floor(v);
    const float tu = u - fu;
    const float tv = v - fv;
    const std::uint32_t i0 = wrap_texel(fu, resolution_);
    const std::uint32_t j0 = wrap_texel(fv, resolution_);
    const std::uint32_t i1 = (i0 + 1) % resolution_;
    const std::uint32_t j1 = (j0 + 1) % resolution_;
    const glm::vec3 top = velocity_texel(i0, j0) * (1.0F - tu) + velocity_texel(i1, j0) * tu;
    const glm::vec3 bottom = velocity_texel(i0, j1) * (1.0F - tu) + velocity_texel(i1, j1) * tu;
    return top * (1.0F - tv) + bottom * tv;
}

glm::vec3 CascadeField::sample(glm::vec2 xz) {
    const float scale = static_cast<float>(resolution_) / patch_m_;
    const float u = texel_coord(xz.x, scale, resolution_);
    const float v = texel_coord(xz.y, scale, resolution_);
    const float fu = std::floor(u);
    const float fv = std::floor(v);
    const float tu = u - fu;
    const float tv = v - fv;
    const std::uint32_t i0 = wrap_texel(fu, resolution_);
    const std::uint32_t j0 = wrap_texel(fv, resolution_);
    const std::uint32_t i1 = (i0 + 1) % resolution_;
    const std::uint32_t j1 = (j0 + 1) % resolution_;
    const glm::vec3 top = texel(i0, j0) * (1.0F - tu) + texel(i1, j0) * tu;
    const glm::vec3 bottom = texel(i0, j1) * (1.0F - tu) + texel(i1, j1) * tu;
    return top * (1.0F - tv) + bottom * tv;
}

void OceanSnapshot::prepare(const OceanReference& ref, double time_s, int cascade_count, bool velocity) {
    time_s_ = time_s;
    cascades_.resize(static_cast<std::size_t>(std::clamp(cascade_count, 0, k_ocean_cascades)));
    for (std::size_t c = 0; c < cascades_.size(); ++c) {
        cascades_[c].prepare(ref, static_cast<int>(c), time_s, velocity);
    }
}

bool OceanSnapshot::has_velocity() const {
    return !cascades_.empty() && cascades_.front().has_velocity();
}

glm::vec3 OceanSnapshot::displacement(glm::vec2 xz) {
    glm::vec3 d(0.0F);
    for (CascadeField& c : cascades_) d += c.sample(xz);
    return d;
}

glm::vec2 OceanSnapshot::source(glm::vec2 xz, int iterations) {
    glm::vec2 x0 = xz;
    for (int i = 0; i < iterations; ++i) {
        const glm::vec3 d = displacement(x0);
        x0 = xz - glm::vec2(d.x, d.z);
    }
    return x0;
}

float OceanSnapshot::height(glm::vec2 xz, int iterations) { return displacement(source(xz, iterations)).y; }

glm::vec3 OceanSnapshot::velocity_at_source(glm::vec2 x0, float depth) {
    glm::vec3 u(0.0F);
    for (CascadeField& c : cascades_) {
        const glm::vec3 v = c.sample_velocity(x0);
        // Airy: the orbital velocity decays as e^{k z} below the surface.
        const float decay = depth > 0.0F && c.velocity_k() > 0.0F
                                ? static_cast<float>(geometry::det::exp(-static_cast<double>(c.velocity_k()) * depth))
                                : 1.0F;
        u += v * decay;
    }
    return u;
}

} // namespace engine::water
