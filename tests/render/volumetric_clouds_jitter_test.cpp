// The march's per-pixel jitter must not print a pattern on the clouds
// (#145, terrain-materials row). The march starts each ray at a jittered
// fraction of its first step; the temporal pass averages the jitter away
// only if it has no spatial structure the accumulation keeps. Interleaved
// gradient noise varies by a near-constant 0.31 per row, and with a
// golden-ratio offset added each frame its rows stayed in phase: across a
// smooth cloud seen at a grazing angle the march's step error printed
// horizontal stripes 4.6 cloud texels apart that 40 frames of accumulation
// did not remove. The jitter is now a spatially white hash advanced along
// the golden-ratio (R1) sequence each frame (cloud_march.slang).
//
// The metric: the row means of the high-passed luminance over the cloud's
// body (a stripe pattern is a periodic signal in them), their spectrum over
// periods of 2..12 texels, and the strongest bin against the band's mean.
// A broadband residue (noise, the cloud's own structure) reads ~2-3; the
// stripes read ~8.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

using quat::test::HostImage;
using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;

// terrain_materials.json's sky: a camera 137 m up looking ~11 degrees above
// the horizon, the scene's sun on its left, the default (weatherless) cloud
// layer: a large cumulus fills the upper right of the frame. At the CI
// capture's render size (1280x720): the rays' spacing at 640x360 did not
// line the step error up into stripes there, so it would not catch them.
[[nodiscard]] VolumetricsScene grazing_cumulus() {
    VolumetricsScene s;
    s.camera = {100.0F, 137.0F, -50.0F};
    s.target = {200.0F, 205.0F, 300.0F};
    s.fov_deg = 55.0F;
    s.extent = {1280, 720};
    s.sun_to = glm::normalize(-glm::vec3(0.85F, -0.45F, 0.12F));
    s.background = glm::vec4(0.3F, 0.5F, 1.0F, 1.0F);
    return s;
}

struct Periodicity {
    double peak_ratio = 0.0; // strongest bin / band mean
    double period = 0.0;     // of the strongest bin, cloud texels
};

// Over the cloud texels [x0, x1) x [y0, y1) of `clouds`.
[[nodiscard]] Periodicity row_periodicity(const HostImage& clouds, std::uint32_t x0,
                                          std::uint32_t x1, std::uint32_t y0, std::uint32_t y1) {
    const auto lum = [&](std::uint32_t x, std::uint32_t y) {
        const glm::vec4 c = clouds.rgba16f(x, y);
        return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b;
    };
    const int n = static_cast<int>(y1 - y0);
    std::vector<double> rows(static_cast<std::size_t>(n), 0.0);
    double mean = 0.0;
    for (int i = 0; i < n; ++i) {
        for (std::uint32_t x = x0; x < x1; ++x) rows[i] += lum(x, y0 + static_cast<std::uint32_t>(i));
        rows[i] /= static_cast<double>(x1 - x0);
        mean += rows[i];
    }
    mean /= n;
    // High-pass: each row mean minus its 9-row box mean (the cloud's own
    // shading gradient), relative to the region's mean luminance.
    std::vector<double> hp(rows.size());
    for (int i = 0; i < n; ++i) {
        double s = 0.0;
        int c = 0;
        for (int k = std::max(0, i - 4); k <= std::min(n - 1, i + 4); ++k, ++c) s += rows[k];
        hp[i] = (rows[i] - s / c) / std::max(mean, 1e-9);
    }
    double peak = 0.0;
    double sum = 0.0;
    int bins = 0;
    Periodicity out;
    for (int f = 1; f <= n / 2; ++f) {
        const double period = static_cast<double>(n) / f;
        if (period < 2.0 || period > 12.0) continue;
        std::complex<double> acc = 0.0;
        for (int i = 0; i < n; ++i) acc += hp[i] * std::polar(1.0, -2.0 * std::numbers::pi * f * i / n);
        const double a = std::abs(acc);
        sum += a;
        ++bins;
        if (a > peak) {
            peak = a;
            out.period = period;
        }
    }
    out.peak_ratio = bins > 0 && sum > 0.0 ? peak / (sum / bins) : 0.0;
    return out;
}

} // namespace

TEST(GpuVolumetricCloudsJitter, NoStripesThroughAGrazingCumulus) {
    QUAT_REQUIRE_GPU(g);
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    constexpr std::uint64_t k_frames = 40; // the CI capture's frame count
    HostImage first;
    HostImage last;
    for (std::uint64_t f = 0; f < k_frames; ++f) {
        VolumetricsScene s = grazing_cumulus();
        s.clouds.time_s = static_cast<float>(f) / 60.0F; // the drift advances, as in the app
        auto out = (*h)->render(s, f, 0.0F);
        ASSERT_OK(out);
        if (f == 0) first = out->clouds;
        last = out->clouds;
    }
    const std::uint32_t w = last.extent.width;
    const std::uint32_t hh = last.extent.height;
    ASSERT_EQ(w, 640U);
    // The cumulus' body: the upper right of the frame, above its base.
    const std::uint32_t x0 = w * 68 / 100;
    const std::uint32_t y1 = hh / 2;
    double coverage = 0.0;
    for (std::uint32_t y = 0; y < y1; ++y) {
        for (std::uint32_t x = x0; x < w; ++x) coverage += 1.0 - last.rgba16f(x, y).a;
    }
    coverage /= static_cast<double>((w - x0) * y1);
    ASSERT_GT(coverage, 0.8) << "the cumulus does not fill the measured region";
    const Periodicity fresh = row_periodicity(first, x0, w, 0, y1);
    const Periodicity settled = row_periodicity(last, x0, w, 0, y1);
    std::printf("[cloud jitter] row periodicity: first frame %.2f (period %.2f), after %u frames "
                "%.2f (period %.2f)\n",
                fresh.peak_ratio, fresh.period, static_cast<unsigned>(k_frames),
                settled.peak_ratio, settled.period);
    // Interleaved gradient noise with a golden-ratio offset read 8.3 fresh
    // and 7.4 after 40 frames (period 4.62 texels); the white + R1 jitter
    // reads 2.3 and 3.1 (no period stands out).
    EXPECT_LT(settled.peak_ratio, 4.5) << "the jitter prints stripes the accumulation keeps";
    EXPECT_LT(fresh.peak_ratio, 5.0) << "a single frame's jitter has a spatial pattern";
}
