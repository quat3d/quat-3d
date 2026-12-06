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

// A kerb's foot: a few texels of the window are the step's top, 3 cm above
// the ground the point stands on. The point is buried all the same: the
// verdict must not dip there (a thin dark line of the covered material ran
// along the snowfall scene's path edge when it did, #669).
TEST(SnowCover, AKerbsFootIsFullyBuried) {
    const float depth = 0.225F; // the snowfall scene's 0.75 of 0.3 m
    for (int stepped = 0; stepped <= 8; ++stepped) {
        std::array<float, 16> bed{};
        for (std::size_t i = 0; i < 16; ++i) bed[i] = i < static_cast<std::size_t>(stepped) ? -0.03F : 0.0F;
        for (float f : {0.0F, 0.37F, 0.5F, 1.0F}) {
            EXPECT_FLOAT_EQ(w::snow_burial_filtered(bed, {f, f}, depth), 1.0F)
                << stepped << " step texels of 16, sub-texel " << f;
        }
    }
    // A roof is still no snowpack: texels 2 m above bury nothing.
    std::array<float, 16> roof{};
    roof.fill(-2.0F);
    EXPECT_FLOAT_EQ(w::snow_burial_filtered(roof, {0.5F, 0.5F}, depth), 0.0F);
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
    in.normal_y = 1.0F;
    EXPECT_GT(w::snow_coverage(in), 0.95F);          // open flat ground
    in.normal_y = 0.0F;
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


// ---- Sparkle ---------------------------------------------------------------------------

// The light and eye directions that make a cell's facet the mirror: h = facet.
struct Mirror {
    glm::vec3 v, l;
};
Mirror mirror_of(const glm::vec3& facet) {
    const glm::vec3 v = glm::normalize(glm::vec3(0.3F, 0.8F, 0.5F));
    return {v, glm::reflect(-v, facet)};
}

TEST(SnowSparkle, GlintsWhereAFacetMirrorsTheLightToTheEye) {
    const glm::vec3 p{1.234F, 0.0F, -2.5F};
    const glm::vec3 n{0.0F, 1.0F, 0.0F};
    const glm::vec3 facet = w::snow_sparkle_facet(p, n);
    EXPECT_NEAR(glm::length(facet), 1.0F, 1e-5F);
    const Mirror m = mirror_of(facet);
    const float s = w::snow_sparkle(p, n, m.v, m.l, 0.001F);
    EXPECT_GT(s, 0.0F);
    EXPECT_LE(s, w::k_snow_sparkle_strength);
    // A light below the horizon of the surface gives none.
    EXPECT_FLOAT_EQ(w::snow_sparkle(p, n, m.v, -m.l, 0.001F), 0.0F);
}

TEST(SnowSparkle, IsZeroAwayFromTheMirrorDirection) {
    const glm::vec3 n{0.0F, 1.0F, 0.0F};
    int lit = 0;
    int total = 0;
    // Light and eye both along the normal: h = n; only facets within ~6
    // degrees of n glint, a small share of the lattice.
    for (int i = 0; i < 40; ++i) {
        for (int j = 0; j < 40; ++j) {
            const glm::vec3 p{static_cast<float>(i) * 0.0213F, 0.0F, static_cast<float>(j) * 0.0217F};
            const glm::vec3 facet = w::snow_sparkle_facet(p, n);
            const float s = w::snow_sparkle(p, n, n, n, 0.001F);
            if (glm::dot(facet, n) < 0.99F) EXPECT_FLOAT_EQ(s, 0.0F);
            lit += s > 0.0F;
            ++total;
        }
    }
    EXPECT_GT(lit, 0);
    EXPECT_LT(lit, total / 20) << "glints are sparse";
}

TEST(SnowSparkle, FadesToZeroBelowPixelSize) {
    const glm::vec3 p{1.234F, 0.0F, -2.5F};
    const glm::vec3 n{0.0F, 1.0F, 0.0F};
    const Mirror m = mirror_of(w::snow_sparkle_facet(p, n));
    const float cell = w::k_snow_sparkle_cell_m;
    EXPECT_FLOAT_EQ(w::snow_sparkle(p, n, m.v, m.l, cell), 0.0F) << "a pixel as big as a cell";
    EXPECT_FLOAT_EQ(w::snow_sparkle(p, n, m.v, m.l, 4.0F * cell), 0.0F);
    // Monotone: the smaller the pixel the stronger, up to the full glint.
    float prev = 0.0F;
    for (float px = cell; px > cell / 8.0F; px *= 0.9F) {
        const float s = w::snow_sparkle(p, n, m.v, m.l, px);
        EXPECT_GE(s, prev - 1e-6F);
        prev = s;
    }
    EXPECT_GT(prev, 0.0F);
}

TEST(SnowSparkle, IsBoundedAndStableInWorldSpace) {
    const glm::vec3 n = glm::normalize(glm::vec3(0.2F, 1.0F, 0.1F));
    float most = 0.0F;
    for (int i = 0; i < 2000; ++i) {
        const glm::vec3 p{static_cast<float>(i % 50) * 0.011F, 0.0F, static_cast<float>(i / 50) * 0.013F};
        const Mirror m = mirror_of(w::snow_sparkle_facet(p, n));
        const float s = w::snow_sparkle(p, n, m.v, m.l, 0.0005F);
        EXPECT_GE(s, 0.0F);
        EXPECT_LE(s, w::k_snow_sparkle_strength + 1e-6F);
        most = std::max(most, s);
        // The same point gives the same glint (no time or view dependence in the cell).
        EXPECT_EQ(s, w::snow_sparkle(p, n, m.v, m.l, 0.0005F));
    }
    EXPECT_GT(most, 0.0F);
    // Points inside one cell share a facet.
    const glm::vec3 a{0.405F, 0.0F, 0.205F};
    EXPECT_EQ(w::snow_sparkle_facet(a, n), w::snow_sparkle_facet(a + glm::vec3(0.005F, 0.0F, 0.005F), n));
}

// ---- Falling flakes --------------------------------------------------------------------

TEST(SnowFlake, IsDrawnBetweenOnePointFiveAndSixPixels) {
    const float px = 0.004F;
    EXPECT_FLOAT_EQ(w::flake_drawn_size(0.0001F, px), 1.5F * px); // sub-pixel: a small dot
    EXPECT_FLOAT_EQ(w::flake_drawn_size(0.5F, px), 6.0F * px);    // a near flake is a dot, not a disc
    EXPECT_FLOAT_EQ(w::flake_drawn_size(3.0F * px, px), 3.0F * px);
}

TEST(SnowFlake, CoverageTheClampRemovesMovesIntoAlpha) {
    const float px = 0.004F;
    // Sub-pixel flake: alpha carries the lost area share (linear, not by area).
    EXPECT_NEAR(w::flake_alpha(0.75F * px, px, 10.0F), 0.9F * 0.75F / 1.5F, 1e-5F);
    // Resolved flake: full opacity (the 0.9 ceiling).
    EXPECT_NEAR(w::flake_alpha(3.0F * px, px, 10.0F), 0.9F, 1e-5F);
    EXPECT_LE(w::flake_alpha(1.0F, px, 10.0F), 0.9F) << "a huge flake is clamped, never brighter";
}

TEST(SnowFlake, IsTransparentInsideThirtyCentimetresAndOpaqueBeyondOneAndAHalf) {
    const float px = 0.004F;
    EXPECT_FLOAT_EQ(w::flake_alpha(3.0F * px, px, 0.0F), 0.0F);
    EXPECT_FLOAT_EQ(w::flake_alpha(3.0F * px, px, 0.3F), 0.0F);
    EXPECT_NEAR(w::flake_alpha(3.0F * px, px, 1.5F), 0.9F, 1e-5F);
    EXPECT_NEAR(w::flake_alpha(3.0F * px, px, 40.0F), 0.9F, 1e-5F);
    float prev = 0.0F;
    for (float d = 0.3F; d <= 1.5F; d += 0.05F) {
        const float a = w::flake_alpha(3.0F * px, px, d);
        EXPECT_GE(a, prev - 1e-6F);
        prev = a;
    }
}

} // namespace
