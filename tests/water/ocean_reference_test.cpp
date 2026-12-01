// The FFT ocean's CPU reference (ROADMAP R16.1): the spectrum against the
// closed-form JONSWAP / Hasselmann relations, the FFT against a direct DFT,
// the evolved surface against a direct sum of its waves, and the height
// query's inversion of the choppy displacement.

#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

#include "engine/water/ocean_reference.hpp"
#include "engine/water/ocean_spectrum.hpp"

namespace w = engine::water;

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;

w::OceanSurfaceParams small_ocean() {
    w::OceanSurfaceParams p;
    p.layout.resolution = 64;
    p.layout.patch_m = {200.0F, 40.0F, 8.0F};
    return p;
}

// Trapezoid integral of f over [a, b].
template <class F> double integrate(F f, double a, double b, int steps) {
    const double h = (b - a) / steps;
    double sum = 0.5 * (f(a) + f(b));
    for (int i = 1; i < steps; ++i) sum += f(a + i * h);
    return sum * h;
}

} // namespace

TEST(OceanSpectrum, JonswapPeaksAtThePeakFrequency) {
    w::OceanSpectrumParams p;
    p.depth_m = 5000.0F;
    const float wp = w::jonswap_peak_omega(p.wind_speed, p.fetch_m);
    EXPECT_GT(w::jonswap(p, wp), w::jonswap(p, wp * 0.9F));
    EXPECT_GT(w::jonswap(p, wp), w::jonswap(p, wp * 1.1F));
    EXPECT_EQ(w::jonswap(p, 0.0F), 0.0F);
    // A stronger wind has a lower peak frequency and more energy.
    EXPECT_LT(w::jonswap_peak_omega(20.0F, p.fetch_m), wp);
    // A light wind over a long fetch is a fully developed sea: the
    // Pierson-Moskowitz peak w_p = 0.855 g / U, whatever the fetch beyond.
    EXPECT_NEAR(w::jonswap_peak_omega(3.0F, 500000.0F), 0.855F * w::k_gravity / 3.0F, 0.01F);
    EXPECT_EQ(w::jonswap_peak_omega(3.0F, 500000.0F), w::jonswap_peak_omega(3.0F, 100000.0F));
}

TEST(OceanSpectrum, IntegratesToTheClosedFormVariance) {
    // Without peak enhancement (gamma = 1) JONSWAP is the Pierson-Moskowitz
    // shape, whose integral is alpha g^2 / (5 w_p^4). Enhancement only adds
    // energy near the peak (about 1.5x for gamma = 3.3).
    w::OceanSpectrumParams p;
    p.wind_speed = 12.0F;
    p.fetch_m = 80000.0F;
    p.depth_m = 5000.0F;
    p.peak_enhancement = 1.0F;
    const auto m0 = [&] {
        return integrate([&](double o) { return w::jonswap(p, static_cast<float>(o)); }, 0.05, 30.0,
                         40000);
    };
    const double wp = w::jonswap_peak_omega(p.wind_speed, p.fetch_m);
    const double closed = w::jonswap_alpha(p.wind_speed, p.fetch_m) * w::k_gravity * w::k_gravity /
                          (5.0 * wp * wp * wp * wp);
    EXPECT_NEAR(m0(), closed, 2e-3 * closed);
    p.peak_enhancement = 3.3F;
    EXPECT_GT(m0(), 1.3 * closed);
    EXPECT_LT(m0(), 1.8 * closed);
}

TEST(OceanSpectrum, ShallowWaterAttenuatesLongWaves) {
    EXPECT_NEAR(w::tma_attenuation(5.0F, 1000.0F), 1.0F, 1e-6F);
    EXPECT_LT(w::tma_attenuation(0.5F, 2.0F), 0.5F);
    w::OceanSpectrumParams deep;
    deep.depth_m = 1000.0F;
    w::OceanSpectrumParams shallow = deep;
    shallow.depth_m = 3.0F;
    const float wp = w::jonswap_peak_omega(deep.wind_speed, deep.fetch_m);
    EXPECT_LT(w::jonswap(shallow, wp), w::jonswap(deep, wp));
}

TEST(OceanSpectrum, SpreadingIntegratesToOne) {
    w::OceanSpectrumParams p;
    const float wp = w::jonswap_peak_omega(p.wind_speed, p.fetch_m);
    for (float swell : {0.0F, 0.6F, 1.0F}) {
        p.swell = swell;
        for (float ratio : {0.5F, 1.0F, 1.5F, 3.0F}) {
            const double total = integrate(
                [&](double t) { return w::directional_spread(p, wp * ratio, static_cast<float>(t)); },
                -k_pi, k_pi, 4000);
            EXPECT_NEAR(total, 1.0, 2e-3) << "swell " << swell << " ratio " << ratio;
        }
    }
    // Downwind carries more energy than crosswind; swell narrows the spread.
    p.swell = 0.0F;
    const float wide = w::directional_spread(p, wp, 0.0F);
    EXPECT_GT(wide, w::directional_spread(p, wp, k_pi * 0.5F));
    p.swell = 1.0F;
    EXPECT_GT(w::directional_spread(p, wp, 0.0F), wide);
}

TEST(OceanSpectrum, LogGammaMatchesTheStandardLibrary) {
    for (float x : {0.05F, 0.5F, 1.0F, 2.5F, 7.0F, 30.0F, 150.0F}) {
        EXPECT_NEAR(w::log_gamma(x), std::lgamma(x), 2e-5F * std::max(1.0F, std::abs(std::lgamma(x))))
            << x;
    }
}

TEST(OceanSpectrum, DispersionApproachesDeepAndShallowLimits) {
    const float k = 0.5F;
    EXPECT_NEAR(w::dispersion(k, 1000.0F), std::sqrt(w::k_gravity * k), 1e-5F);
    const float h = 0.5F; // kh = 0.25: shallow, w ~ k sqrt(g h)
    EXPECT_NEAR(w::dispersion(k, h), k * std::sqrt(w::k_gravity * h), 0.02F * k * std::sqrt(w::k_gravity * h));
    // The derivative is the group velocity: g / (2 w) in deep water.
    EXPECT_NEAR(w::dispersion_derivative(k, 1000.0F), w::k_gravity / (2.0F * w::dispersion(k, 1000.0F)),
                1e-5F);
}

TEST(OceanSpectrum, CascadeBandsTileTheWavenumbers) {
    const w::OceanCascadeLayout layout;
    ASSERT_TRUE(w::valid_layout(layout));
    EXPECT_EQ(w::cascade_band(layout, 0).k_min, 0.0F);
    for (int c = 1; c < w::k_ocean_cascades; ++c) {
        EXPECT_EQ(w::cascade_band(layout, c).k_min, w::cascade_band(layout, c - 1).k_max);
    }
    w::OceanCascadeLayout bad = layout;
    bad.resolution = 100;
    EXPECT_FALSE(w::valid_layout(bad));
    bad = layout;
    bad.patch_m = {50.0F, 85.0F, 15.0F};
    EXPECT_FALSE(w::valid_layout(bad));
}

TEST(OceanSpectrum, DiscreteSpectrumCarriesTheContinuousVariance) {
    // Summed over all cascades, the bins hold the spectrum's variance (the
    // random draw makes it a sample: a few percent off).
    w::OceanSurfaceParams p;
    p.spectrum.depth_m = 5000.0F;
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    const float hs = w::discrete_significant_height(ref.spectra());
    const double m0 = integrate(
        [&](double o) { return w::jonswap(p.spectrum, static_cast<float>(o)); }, 0.05, 30.0, 40000);
    EXPECT_NEAR(hs, 4.0 * std::sqrt(m0), 0.06 * 4.0 * std::sqrt(m0));
}

TEST(OceanSpectrum, SpectrumIsDeterministicAndSeeded) {
    const w::OceanSurfaceParams p = small_ocean();
    const auto a = w::build_cascade_spectrum(p.spectrum, p.layout, 0);
    const auto b = w::build_cascade_spectrum(p.spectrum, p.layout, 0);
    EXPECT_EQ(a.h0, b.h0);
    w::OceanSpectrumParams other = p.spectrum;
    other.seed = 7;
    EXPECT_NE(w::build_cascade_spectrum(other, p.layout, 0).h0, a.h0);
}

TEST(OceanFft, MatchesADirectDft) {
    constexpr std::uint32_t n = 16;
    std::vector<std::complex<float>> grid(n * n);
    for (std::uint32_t i = 0; i < n * n; ++i) {
        grid[i] = {std::sin(0.37F * static_cast<float>(i)), std::cos(1.3F * static_cast<float>(i * i % 17))};
    }
    const auto input = grid;
    w::inverse_fft_2d(grid, n);
    for (std::uint32_t y = 0; y < n; ++y) {
        for (std::uint32_t x = 0; x < n; ++x) {
            std::complex<double> sum = 0.0;
            for (std::uint32_t v = 0; v < n; ++v) {
                for (std::uint32_t u = 0; u < n; ++u) {
                    const double a = 2.0 * std::numbers::pi * static_cast<double>(u * x + v * y) / n;
                    sum += std::complex<double>(input[v * n + u]) * std::polar(1.0, a);
                }
            }
            EXPECT_NEAR(grid[y * n + x].real(), sum.real(), 1e-4);
            EXPECT_NEAR(grid[y * n + x].imag(), sum.imag(), 1e-4);
        }
    }
}

TEST(OceanReference, FieldMatchesADirectSumOfWaves) {
    // Every texel of the FFT field equals the direct sum over the bins of
    // Tessendorf's eqs. 26 and 29 (in double).
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    const double t = 1234.567;
    for (int c = 0; c < w::k_ocean_cascades; ++c) {
        w::CascadeField field;
        ref.evaluate(c, t, field);
        const auto& s = ref.spectra()[static_cast<std::size_t>(c)];
        const int n = static_cast<int>(s.resolution);
        const double tau = w::ocean_time_fraction(t);
        float peak = 0.0F;
        for (std::uint32_t j = 0; j < field.resolution(); ++j) {
            for (std::uint32_t i = 0; i < field.resolution(); ++i) peak = std::max(peak, std::abs(field.texel(i, j).y));
        }
        ASSERT_GT(peak, 0.0F);
        for (int probe = 0; probe < 6; ++probe) {
            const int x = (probe * 13 + 5) % n;
            const int y = (probe * 29 + 11) % n;
            glm::dvec3 sum(0.0);
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n; ++i) {
                    const std::size_t idx = static_cast<std::size_t>(j * n + i);
                    if (s.h0[idx] == glm::vec2(0.0F)) continue;
                    const double kx = 2.0 * std::numbers::pi * (i < n / 2 ? i : i - n) / s.patch_m;
                    const double kz = 2.0 * std::numbers::pi * (j < n / 2 ? j : j - n) / s.patch_m;
                    const double kl = std::sqrt(kx * kx + kz * kz);
                    const double cyc = s.omega_steps[idx] * tau;
                    const double omega_t = 2.0 * std::numbers::pi * (cyc - std::floor(cyc));
                    // This bin and its mirror's conjugate make the real wave
                    // A cos(k.x - w t + phi), travelling along k.
                    const std::complex<double> h0(s.h0[idx].x, s.h0[idx].y);
                    const double kx_x = kx * x * s.patch_m / n + kz * y * s.patch_m / n;
                    const std::complex<double> e = std::polar(1.0, kx_x - omega_t);
                    const double re = 2.0 * (h0 * e).real();
                    const double im = 2.0 * (h0 * e).imag();
                    sum.y += re;      // A cos(k.x - w t + phi)
                    sum.x -= kx / kl * im; // -k_hat A sin(k.x - w t + phi)
                    sum.z -= kz / kl * im;
                }
            }
            const glm::vec3 got = field.texel(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y));
            const double tol = 2e-4 * peak + 1e-6;
            EXPECT_NEAR(got.y, sum.y, tol) << "cascade " << c;
            EXPECT_NEAR(got.x, p.choppiness * sum.x, tol * 2.0) << "cascade " << c;
            EXPECT_NEAR(got.z, p.choppiness * sum.z, tol * 2.0) << "cascade " << c;
        }
    }
}

TEST(OceanReference, SurfaceRepeatsAfterTheRepeatPeriod) {
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    w::CascadeField a;
    w::CascadeField b;
    ref.evaluate(1, 17.25, a);
    ref.evaluate(1, 17.25 + 3.0 * w::k_ocean_repeat_s, b);
    for (std::uint32_t j = 0; j < a.resolution(); ++j) {
        for (std::uint32_t i = 0; i < a.resolution(); ++i) ASSERT_NEAR(a.texel(i, j).y, b.texel(i, j).y, 1e-4F);
    }
}

TEST(OceanReference, EvaluationIsDeterministic) {
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference r1;
    w::OceanReference r2;
    ASSERT_TRUE(r1.configure(p));
    ASSERT_TRUE(r2.configure(p));
    for (int c = 0; c < w::k_ocean_cascades; ++c) {
        w::CascadeField a;
        w::CascadeField b;
        r1.evaluate(c, 42.0, a);
        r2.evaluate(c, 42.0, b);
        for (std::uint32_t j = 0; j < a.resolution(); ++j) {
            for (std::uint32_t i = 0; i < a.resolution(); ++i) ASSERT_EQ(a.texel(i, j), b.texel(i, j));
        }
    }
}

TEST(OceanReference, HeightQueryInvertsTheChoppyDisplacement) {
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    w::OceanSnapshot snap;
    snap.prepare(ref, 10.0, w::k_ocean_cascades);
    // Displace a grid point; the height query at the displaced position must
    // return its elevation.
    for (int probe = 0; probe < 20; ++probe) {
        const glm::vec2 x0(static_cast<float>(probe) * 7.3F - 40.0F, static_cast<float>(probe) * -3.1F + 15.0F);
        const glm::vec3 d = snap.displacement(x0);
        const glm::vec2 moved = x0 + glm::vec2(d.x, d.z);
        EXPECT_NEAR(snap.height(moved, 12), d.y, 2e-3F) << probe;
    }
}

TEST(OceanReference, SamplingWrapsPeriodically) {
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    w::CascadeField f;
    ref.evaluate(0, 3.0, f);
    const glm::vec2 x(13.7F, -201.2F);
    const glm::vec3 a = f.sample(x);
    const glm::vec3 b = f.sample(x + glm::vec2(f.patch_m(), -2.0F * f.patch_m()));
    EXPECT_NEAR(a.y, b.y, 1e-4F);
    // At a texel centre the sample is the texel.
    const float texel = f.patch_m() / static_cast<float>(f.resolution());
    EXPECT_NEAR(f.sample(glm::vec2(3.0F * texel, 5.0F * texel)).y, f.texel(3, 5).y, 1e-5F);
}

// sample() as it was before #356 (floor, int conversion, integer wrap):
// valid while |x| * N / L < 2^31.
static glm::vec3 int_wrapped_sample(w::CascadeField& f, glm::vec2 xz) {
    const auto n = static_cast<int>(f.resolution());
    const float scale = static_cast<float>(f.resolution()) / f.patch_m();
    const float u = xz.x * scale;
    const float v = xz.y * scale;
    const float fu = std::floor(u);
    const float fv = std::floor(v);
    const float tu = u - fu;
    const float tv = v - fv;
    const auto wrap = [n](int i) { return static_cast<std::uint32_t>(((i % n) + n) % n); };
    const std::uint32_t i0 = wrap(static_cast<int>(fu));
    const std::uint32_t j0 = wrap(static_cast<int>(fv));
    const std::uint32_t i1 = (i0 + 1) % f.resolution();
    const std::uint32_t j1 = (j0 + 1) % f.resolution();
    const glm::vec3 top = f.texel(i0, j0) * (1.0F - tu) + f.texel(i1, j0) * tu;
    const glm::vec3 bottom = f.texel(i0, j1) * (1.0F - tu) + f.texel(i1, j1) * tu;
    return top * (1.0F - tv) + bottom * tv;
}

TEST(OceanReference, InRangeSamplesAreBitIdenticalToTheIntegerWrap) {
    // #356 moved the periodic wrap into floating point; with N a power of two
    // it is exact, so every in-range sample is unchanged (the golden ocean
    // heights and the GPU comparison depend on it).
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    for (int c = 0; c < 3; ++c) {
        w::CascadeField f;
        ref.evaluate(c, 12.25, f);
        for (const float x : {0.0F, 0.37F, -0.37F, 13.7F, -201.2F, 999.99F, -5000.5F, 123456.7F, -1.0e6F, 1.0e6F}) {
            for (const float z : {0.0F, 2.5F, -77.125F, 640.3F, -999999.0F}) {
                const glm::vec3 a = f.sample(glm::vec2(x, z));
                const glm::vec3 b = int_wrapped_sample(f, glm::vec2(x, z));
                EXPECT_EQ(a, b) << "cascade " << c << " at (" << x << ", " << z << ")";
            }
        }
    }
}

TEST(OceanReference, HugeCoordinatesSampleFinitely) {
    // #356: |x| * N / L >= 2^31 made the int conversion undefined, and a
    // coordinate whose texel position overflows a float gave NaN. Buoyancy
    // samples arbitrary body positions, so any finite input must be safe.
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    w::CascadeField f;
    ref.evaluate(2, 3.0, f); // 8 m patch, 64 texels: 8 texels per metre
    constexpr float big = std::numeric_limits<float>::max();
    for (const glm::vec2 xz : {glm::vec2(3.0e9F, -5.0e9F), glm::vec2(1.0e30F, 0.0F), glm::vec2(-1.0e30F, 1.0e20F),
                               glm::vec2(big, -big), glm::vec2(1.0e38F, 0.5F)}) {
        const glm::vec3 d = f.sample(xz);
        EXPECT_TRUE(std::isfinite(d.x) && std::isfinite(d.y) && std::isfinite(d.z))
            << "(" << xz.x << ", " << xz.y << ")";
    }
    // Lazy row resolution takes the same path: at most the two rows a
    // bilinear read touches.
    w::CascadeField lazy;
    lazy.prepare(ref, 2, 3.0);
    lazy.resolve_rows(1.0e30F, 1.0e30F);
    EXPECT_LE(lazy.rows_resolved(), 2U);
    lazy.resolve_rows(5.0F, 4.0F); // empty span
    EXPECT_LE(lazy.rows_resolved(), 2U);
    EXPECT_TRUE(std::isfinite(lazy.sample(glm::vec2(0.0F, 1.0e30F)).y));
    // A span the float can no longer resolve (inf) falls back to every row.
    lazy.resolve_rows(-big, big);
    EXPECT_EQ(lazy.rows_resolved(), lazy.resolution());
}

TEST(OceanReference, LazyRowsMatchTheWholeField) {
    // A row resolved on demand equals the same row of a fully resolved field,
    // whatever was resolved before it.
    const w::OceanSurfaceParams p = small_ocean();
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(p));
    w::CascadeField whole;
    ref.evaluate(1, 77.5, whole);
    w::CascadeField lazy;
    lazy.prepare(ref, 1, 77.5);
    EXPECT_EQ(lazy.rows_resolved(), 0U);
    EXPECT_EQ(lazy.texel(9, 40), whole.texel(9, 40));
    EXPECT_EQ(lazy.texel(63, 3), whole.texel(63, 3));
    EXPECT_EQ(lazy.rows_resolved(), 2U);
}

TEST(OceanReference, LongWaveCascadesTransformOnlyTheirBand) {
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(w::OceanSurfaceParams{}));
    const auto spectra = ref.spectra();
    // The swell cascade's band reaches 6 waves per 85 m patch: |n| <= 35 of 256.
    EXPECT_LT(spectra[0].active_columns.size(), 80U);
    EXPECT_LT(spectra[1].active_columns.size(), 80U);
}

TEST(OceanSpectrum, SignificantHeightIntegratesTheSpectrum) {
    w::OceanSpectrumParams p;
    p.depth_m = 5000.0F;
    const double m0 = integrate([&](double o) { return w::jonswap(p, static_cast<float>(o)); }, 0.02, 40.0,
                                80000);
    EXPECT_NEAR(w::significant_height(p), 4.0 * std::sqrt(m0), 0.01 * 4.0 * std::sqrt(m0));
    p.amplitude_scale = 2.0F;
    EXPECT_NEAR(w::significant_height(p), 8.0 * std::sqrt(m0), 0.02 * 4.0 * std::sqrt(m0));
}
