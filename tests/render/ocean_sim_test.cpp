// The FFT ocean on the GPU (R16.1): OceanSimPass's displacement matches the
// CPU reference (engine::water) texel for texel on every cascade, its runs
// are deterministic, and its foam follows the Jacobian.
//
// Tolerance: the GPU stores displacement as RGBA16F, so each texel carries a
// half-float rounding of 2^-11 of its value; the float FFTs (Stockham on the
// GPU, Cooley-Tukey on the CPU) and the GPU's transcendental functions add
// around 1e-5 of the field's amplitude. A texel must match within
// 1 mm + 0.1 % of its value, and the RMS error over a cascade must stay below
// 2e-4 of the significant wave height (lavapipe measures 0.84e-4 on the
// swell cascade, almost all of it half-float rounding).

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/ocean_sim_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/water/ocean_reference.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace w = engine::water;

w::OceanSurfaceParams sea() {
    w::OceanSurfaceParams p;
    p.spectrum.wind_speed = 12.0F;
    p.spectrum.wind_direction = glm::normalize(glm::vec2(0.8F, -0.6F));
    p.spectrum.swell = 0.3F;
    p.spectrum.seed = 5;
    p.choppiness = 1.0F;
    return p; // the default 256 x 3 cascades layout
}

// Runs one frame of the pass and waits for it.
void run_frame(quat::test::GpuContext& g, r::OceanSimPass& pass, const r::OceanSimInputs& in) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto out = pass.add_to_graph(graph, in);
    ASSERT_OK(out);
    ASSERT_OK(graph.compile());
    ASSERT_OK(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
}

} // namespace

TEST(OceanSimLayout, SpectrumConstantsFollowTheReference) {
    const w::OceanSurfaceParams p = sea();
    const r::OceanSpectrumGpu gpu = r::pack_ocean_spectrum(p);
    EXPECT_FLOAT_EQ(gpu.jonswap.x, w::jonswap_peak_omega(p.spectrum.wind_speed, p.spectrum.fetch_m));
    EXPECT_FLOAT_EQ(gpu.band_max.y, w::cascade_band(p.layout, 1).k_max);
    EXPECT_EQ(gpu.info.x, p.layout.resolution);
    EXPECT_NEAR(glm::length(glm::vec2(gpu.wind)), 1.0F, 1e-6F);
    EXPECT_LT(r::ocean_foam_threshold(0.0F), -1.0F); // no foam at all
    EXPECT_GT(r::ocean_foam_threshold(2.0F), r::ocean_foam_threshold(1.0F));
}

TEST(GpuOceanSim, DisplacementMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::OceanSimPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    r::OceanSimInputs in;
    in.surface = sea();
    in.time_s = 1234.375; // wraps: the clock's fraction of the repeat period
    run_frame(*g, *pass, in);

    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(in.surface));
    const float hs = w::discrete_significant_height(ref.spectra());
    const std::uint32_t n = in.surface.layout.resolution;
    for (int c = 0; c < w::k_ocean_cascades; ++c) {
        w::CascadeField cpu;
        ref.evaluate(c, in.time_s, cpu);
        auto gpu = quat::test::read_rgba16f(*g, pass->displacement_image(), 0,
                                            static_cast<std::uint32_t>(c), n, n);
        ASSERT_OK(gpu);
        double sq = 0.0;
        float worst = 0.0F;
        float peak = 0.0F;
        int bad = 0;
        for (std::uint32_t j = 0; j < n; ++j) {
            for (std::uint32_t i = 0; i < n; ++i) {
                const glm::vec3 want = cpu.texel(i, j);
                const glm::vec3 got = glm::vec3((*gpu)[j * n + i]);
                for (int a = 0; a < 3; ++a) {
                    const float err = std::abs(got[a] - want[a]);
                    sq += static_cast<double>(err) * err;
                    worst = std::max(worst, err);
                    peak = std::max(peak, std::abs(want[a]));
                    if (err > 1e-3F + 1e-3F * std::abs(want[a])) ++bad;
                }
            }
        }
        const double rms = std::sqrt(sq / (3.0 * n * n));
        std::printf("[ocean] cascade %d: peak %.4f m, max error %.2e m, rms %.2e m (Hs %.3f m)\n", c,
                    peak, worst, rms, hs);
        EXPECT_GT(peak, 1e-3F) << "cascade " << c << " is flat";
        EXPECT_EQ(bad, 0) << "cascade " << c << ": max error " << worst;
        EXPECT_LT(rms, 2e-4 * hs) << "cascade " << c;
    }
}

TEST(GpuOceanSim, RunsAreDeterministicAndFoamFollowsTheJacobian) {
    QUAT_REQUIRE_GPU(g);
    auto a = r::OceanSimPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    auto b = r::OceanSimPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(a);
    ASSERT_OK(b);
    r::OceanSimInputs in;
    in.surface = sea();
    in.surface.spectrum.wind_speed = 18.0F; // steep enough to break
    in.surface.choppiness = 1.4F;
    in.time_s = 40.0;
    in.dt = 1.0F / 60.0F;
    run_frame(*g, *a, in);
    run_frame(*g, *b, in);
    const std::uint32_t n = in.surface.layout.resolution;
    for (std::uint32_t c = 0; c < static_cast<std::uint32_t>(w::k_ocean_cascades); ++c) {
        auto da = quat::test::read_rgba16f(*g, a->displacement_image(), 0, c, n, n);
        auto db = quat::test::read_rgba16f(*g, b->displacement_image(), 0, c, n, n);
        ASSERT_OK(da);
        ASSERT_OK(db);
        EXPECT_EQ(*da, *db) << "cascade " << c;
    }
    // Foam (per cascade): 1 where the surface folds (J below the threshold),
    // 0 where it is stretched; it lingers on the next frame and decays.
    float best = 0.0F;
    std::size_t texel = 0;
    std::uint32_t layer = 0;
    for (std::uint32_t c = 0; c < static_cast<std::uint32_t>(w::k_ocean_cascades); ++c) {
        auto t0 = quat::test::read_rgba16f(*g, a->turbulence_image(), 0, c, n, n);
        ASSERT_OK(t0);
        float min_j = 1e9F;
        for (std::size_t i = 0; i < t0->size(); ++i) {
            const glm::vec4 t = (*t0)[i];
            min_j = std::min(min_j, t.y);
            if (t.y < r::ocean_foam_threshold(1.0F) - 0.25F) EXPECT_NEAR(t.x, 1.0F, 1e-3F);
            if (t.y > r::ocean_foam_threshold(1.0F)) EXPECT_EQ(t.x, 0.0F);
            if (t.x > best) {
                best = t.x;
                texel = i;
                layer = c;
            }
        }
        std::printf("[ocean] cascade %u: min Jacobian %.3f\n", c, min_j);
    }
    ASSERT_GT(best, 0.5F) << "an 18 m/s sea should break somewhere";
    in.time_s += 0.5;
    in.dt = 0.5F;
    run_frame(*g, *a, in);
    auto t1 = quat::test::read_rgba16f(*g, a->turbulence_image(), 0, layer, n, n);
    ASSERT_OK(t1);
    // At least the old foam, decayed: exp(-0.5 / 2.5) = 0.82.
    EXPECT_GE((*t1)[texel].x, best * std::exp(-0.5F / in.foam_decay_s) - 2e-3F);
}

TEST(GpuOceanSim, DerivativesMatchADirectSumOfWaves) {
    // Slopes and displacement derivatives (what shading and foam read)
    // against Tessendorf's sums over the CPU spectrum's bins, in double:
    //   dh/dx = sum -2 kx Im(z),  l dDx/dx = sum -2 l (kx^2 / k) Re(z), ...
    // with z = h0 e^{i (k.x - w t)}.
    QUAT_REQUIRE_GPU(g);
    auto pass = r::OceanSimPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    r::OceanSimInputs in;
    in.surface = sea();
    in.time_s = 77.0;
    run_frame(*g, *pass, in);
    w::OceanReference ref;
    ASSERT_TRUE(ref.configure(in.surface));
    const std::uint32_t n = in.surface.layout.resolution;
    const double lambda = in.surface.choppiness;
    for (int c = 0; c < 2; ++c) {
        auto gpu = quat::test::read_rgba16f(*g, pass->derivatives_image(), 0, static_cast<std::uint32_t>(c), n, n);
        ASSERT_OK(gpu);
        const auto& s = ref.spectra()[static_cast<std::size_t>(c)];
        const double tau = w::ocean_time_fraction(in.time_s);
        const double cell = s.patch_m / n;
        for (int probe = 0; probe < 4; ++probe) {
            const std::uint32_t x = (static_cast<std::uint32_t>(probe) * 61U + 7U) % n;
            const std::uint32_t y = (static_cast<std::uint32_t>(probe) * 97U + 31U) % n;
            glm::dvec4 want(0.0);
            double scale = 0.0;
            for (const std::uint32_t idx : s.active_bins) {
                const int i = static_cast<int>(idx % n);
                const int j = static_cast<int>(idx / n);
                const int in_ = static_cast<int>(n);
                const double kx = 2.0 * std::numbers::pi * (i < in_ / 2 ? i : i - in_) / s.patch_m;
                const double kz = 2.0 * std::numbers::pi * (j < in_ / 2 ? j : j - in_) / s.patch_m;
                const double kl = std::sqrt(kx * kx + kz * kz);
                const double cyc = s.omega_steps[idx] * tau;
                const double wt = 2.0 * std::numbers::pi * (cyc - std::floor(cyc));
                const std::complex<double> z = std::complex<double>(s.h0[idx].x, s.h0[idx].y) *
                                               std::polar(1.0, kx * x * cell + kz * y * cell - wt);
                want.x += -2.0 * kx * z.imag();
                want.y += -2.0 * kz * z.imag();
                want.z += -2.0 * lambda * kx * kx / kl * z.real();
                want.w += -2.0 * lambda * kz * kz / kl * z.real();
                scale += 2.0 * kl * std::abs(z);
            }
            const glm::vec4 got = (*gpu)[y * n + x];
            for (int a = 0; a < 4; ++a) {
                EXPECT_NEAR(got[a], want[a], 2e-3 * scale + 1e-4) << "cascade " << c << " probe " << probe;
            }
        }
    }
}
