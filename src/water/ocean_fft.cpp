// Radix-2 inverse FFT for the ocean CPU reference (ROADMAP R16.1). The 2D
// transform runs the rows, transposes, runs the rows again and transposes
// back, so every pass streams through contiguous memory.

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "geometry/det_math.hpp"

#include "engine/water/ocean_reference.hpp"

namespace engine::water {

namespace {

using Complex = std::complex<float>;

} // namespace

std::vector<std::complex<float>> fft_twiddles(std::size_t n) {
    std::vector<Complex> w(n / 2);
    for (std::size_t k = 0; k < w.size(); ++k) {
        const double a = 2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(n);
        double sn = 0.0;
        double cs = 0.0;
        geometry::det::sincos(a, sn, cs); // the same bits on every platform
        w[k] = Complex(static_cast<float>(cs), static_cast<float>(sn));
    }
    return w;
}

namespace {

void fft_line(std::span<Complex> line, std::span<const Complex> w) {
    const std::size_t n = line.size();
    // Bit-reversal permutation with an incrementally reversed counter.
    for (std::size_t i = 0, r = 0; i < n; ++i) {
        if (r > i) std::swap(line[i], line[r]);
        std::size_t bit = n >> 1;
        while (bit != 0 && (r & bit) != 0) {
            r ^= bit;
            bit >>= 1;
        }
        r |= bit;
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const std::size_t half = len / 2;
        const std::size_t stride = n / len;
        for (std::size_t base = 0; base < n; base += len) {
            for (std::size_t k = 0; k < half; ++k) {
                // Plain complex product: std::complex's operator* carries the
                // Annex G infinity handling, several times slower here.
                const Complex tw = w[k * stride];
                const Complex x = line[base + k + half];
                const float tr = tw.real() * x.real() - tw.imag() * x.imag();
                const float ti = tw.real() * x.imag() + tw.imag() * x.real();
                const Complex u = line[base + k];
                line[base + k] = Complex(u.real() + tr, u.imag() + ti);
                line[base + k + half] = Complex(u.real() - tr, u.imag() - ti);
            }
        }
    }
}

void transpose(std::span<Complex> grid, std::size_t n) {
    for (std::size_t j = 0; j < n; ++j) {
        for (std::size_t i = j + 1; i < n; ++i) std::swap(grid[j * n + i], grid[i * n + j]);
    }
}

} // namespace

void inverse_fft_1d(std::span<std::complex<float>> line,
                    std::span<const std::complex<float>> twiddles) {
    fft_line(line, twiddles);
}

void inverse_fft_2d(std::span<std::complex<float>> grid, std::uint32_t n) {
    const auto w = fft_twiddles(n);
    const std::size_t sn = n;
    for (int pass = 0; pass < 2; ++pass) {
        for (std::size_t j = 0; j < sn; ++j) fft_line(grid.subspan(j * sn, sn), w);
        transpose(grid, sn);
    }
}

} // namespace engine::water
