// Snow cover as a material layer (R13.2, #669, #311): the CPU reference of
// SnowLayer's coverage mask, filtered bed and wrap diffuse.

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/weather/snow_cover.hpp"

namespace {

namespace w = engine::weather;

TEST(SnowCover, SteeperFacesHoldSnowOnlyAsTheCoverDeepens) {
    // A dusting: only near-flat faces. Deep: walls at 60 degrees too.
    const float flat = 1.0F;
    const float slope60 = std::cos(glm::radians(60.0F));
    EXPECT_GT(w::snow_slope_cover(flat, 0.4F, 0.0F), 0.9F);
    EXPECT_LT(w::snow_slope_cover(slope60, 0.4F, 0.0F), 0.05F);
    EXPECT_GT(w::snow_slope_cover(slope60, 1.0F, 0.0F), 0.9F);
    // Vertical faces never hold it.
    EXPECT_FLOAT_EQ(w::snow_slope_cover(0.0F, 1.0F, 0.0F), 0.0F);
    // Monotone in the normal's y.
    float prev = -1.0F;
    for (float y = 0.0F; y <= 1.0F; y += 0.01F) {
        const float c = w::snow_slope_cover(y, 0.8F, 0.0F);
        EXPECT_GE(c, prev - 1e-6F);
        prev = c;
    }
}

TEST(SnowCover, NoiseBreaksTheEdgeButNotTheInterior) {
    const float edge_y = w::snow_slope_threshold(0.6F) + 0.5F * w::k_snow_slope_ramp;
    EXPECT_GT(w::snow_slope_cover(edge_y, 0.6F, 0.4F), w::snow_slope_cover(edge_y, 0.6F, -0.4F));
    EXPECT_NEAR(w::snow_slope_cover(1.0F, 0.6F, 0.4F), 1.0F, 1e-6F);
    EXPECT_NEAR(w::snow_slope_cover(1.0F, 0.6F, -0.4F), 1.0F, 1e-6F); // flat ground stays covered
}

TEST(SnowCover, TheEdgeHasAThicknessRampWithZeroSlopeAtBothEnds) {
    const float t0 = w::snow_slope_threshold(1.0F);
    const float eps = 1e-3F;
    const float lo = w::snow_slope_cover(t0 + eps, 1.0F, 0.0F);
    const float hi = 1.0F - w::snow_slope_cover(t0 + w::k_snow_slope_ramp - eps, 1.0F, 0.0F);
    EXPECT_LT(lo, 1e-3F);
    EXPECT_LT(hi, 1e-3F);
}

TEST(SnowCover, BurialIsOneInTheSnowpackAndZeroUnderARoof) {
    const float depth = 0.2F;
    EXPECT_FLOAT_EQ(w::snow_burial(0.0F, depth), 1.0F);       // a flat top is its own bed
    EXPECT_FLOAT_EQ(w::snow_burial(0.5F * depth, depth), 1.0F); // a low riser
    EXPECT_FLOAT_EQ(w::snow_burial(2.0F * depth, depth), 0.0F); // a tall wall
    EXPECT_FLOAT_EQ(w::snow_burial(-1.0F, depth), 0.0F);        // under a roof
}

// A porch: texels left of x = 0 are under a roof (bed above the point), those
// right of it open. The filtered burial must ramp across the edge over more
// than one texel, where a point sample steps at a texel boundary (#311).
TEST(SnowCover, TheFilteredBedRampsOverMoreThanOneTexel) {
    const float depth = 0.2F;
    const int edge = 2; // texels 0..1 covered, 2..3 open (in the 4x4 window)
    auto burial_at = [&](float x_texels) {
        // The window's origin texel follows the point; the point's absolute
        // position in texels is x_texels (cover ends at texel boundary 0).
        const int base = static_cast<int>(std::floor(x_texels - 0.5F));
        const float f = x_texels - 0.5F - static_cast<float>(base);
        std::array<float, 16> bed{};
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                const int texel = base + x - 1;
                bed[static_cast<std::size_t>(y * 4 + x)] = texel < 0 ? -1.0F : 0.0F;
            }
        }
        (void)edge;
        return w::snow_burial_filtered(bed, {f, 0.5F}, depth);
    };
    // Open far right = 1, covered far left = 0.
    EXPECT_NEAR(burial_at(3.0F), 1.0F, 1e-6F);
    EXPECT_NEAR(burial_at(-3.0F), 0.0F, 1e-6F);
    // Count the distinct steps of a point sample vs the filter, sampling at
    // a 1/16 texel pitch: the transition (between 5 % and 95 %) must span
    // more than 1.5 texels, and be monotone.
    float first = 99.0F, last = -99.0F, prev = -1.0F;
    for (float x = -3.0F; x <= 3.0F; x += 1.0F / 16.0F) {
        const float b = burial_at(x);
        EXPECT_GE(b, prev - 1e-6F);
        prev = b;
        if (b > 0.05F) first = std::min(first, x);
        if (b < 0.95F) last = std::max(last, x);
    }
    EXPECT_GT(last - first, 1.5F);
}

TEST(SnowCover, FilteredBedIsContinuousInTheSubTexelPosition) {
    std::array<float, 16> bed{};
    for (std::size_t i = 0; i < 16; ++i) bed[i] = (i % 4 < 2) ? -1.0F : 0.0F;
    float prev = w::snow_burial_filtered(bed, {0.0F, 0.0F}, 0.2F);
    for (float f = 0.01F; f <= 1.0F; f += 0.01F) {
        const float b = w::snow_burial_filtered(bed, {f, 0.3F}, 0.2F);
        EXPECT_LT(std::abs(b - prev), 0.07F);
        prev = b;
    }
}

TEST(SnowCover, CoverageIsSlopeTimesBedTimesNoise) {
    w::SnowCoverInput in;
    in.amount = 0.75F;
    in.geometric_normal_y = 1.0F;
    EXPECT_GT(w::snow_coverage(in), 0.95F);          // open flat ground
    in.geometric_normal_y = 0.0F;
    EXPECT_NEAR(w::snow_coverage(in), 0.0F, 1e-6F);  // a wall, nothing buries it
    in.burial = 1.0F;
    EXPECT_GT(w::snow_coverage(in), 0.95F);          // a buried riser shows the pack
    in.open = 0.5F;
    EXPECT_NEAR(w::snow_coverage(in), 0.5F * w::snow_coverage({.amount = 0.75F, .burial = 1.0F}), 1e-5F);
    in.open = 0.0F;
    EXPECT_FLOAT_EQ(w::snow_coverage(in), 0.0F);     // under a roof, nothing
    in.open = 1.0F;
    in.amount = 0.0F;
    EXPECT_FLOAT_EQ(w::snow_coverage(in), 0.0F);     // no snow, no cover
}

TEST(SnowCover, WrapDiffuseConservesEnergy) {
    // Integral over the sphere of f(cos) = 2 pi * integral f(c) dc must be
    // pi, Lambert's, for every wrap width.
    for (float wrap : {0.0F, 0.2F, 0.35F, 0.6F, 1.0F}) {
        double sum = 0.0;
        const int n = 20000;
        for (int i = 0; i < n; ++i) {
            const float c = -1.0F + 2.0F * (static_cast<float>(i) + 0.5F) / static_cast<float>(n);
            sum += static_cast<double>(w::wrap_diffuse(c, wrap)) * (2.0 / n);
        }
        EXPECT_NEAR(2.0 * std::numbers::pi * sum, std::numbers::pi, 2e-3) << "wrap " << wrap;
    }
    // It reaches past the terminator and dims the head-on face.
    EXPECT_GT(w::wrap_diffuse(-0.1F, w::k_snow_wrap), 0.0F);
    EXPECT_LT(w::wrap_diffuse(1.0F, w::k_snow_wrap), 1.0F);
    EXPECT_FLOAT_EQ(w::wrap_diffuse(-0.5F, w::k_snow_wrap), 0.0F);
}

TEST(SnowCover, AlbedoIsHighButNotWhite) {
    const float mean = (w::k_snow_albedo.r + w::k_snow_albedo.g + w::k_snow_albedo.b) / 3.0F;
    EXPECT_GT(mean, 0.8F);
    EXPECT_LT(mean, 0.9F);
}

} // namespace
