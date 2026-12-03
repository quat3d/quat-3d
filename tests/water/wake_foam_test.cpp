// The interaction foam map's CPU reference (ROADMAP R16.3): recentring by
// whole texels keeps foam where it is in the world and clears the exposed
// strip, the decay reaches the same value at any frame rate, stamps have
// the documented profile, junk or excess stamps are dropped, and the tile
// bins the GPU stamps from lose nothing.

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/water/wake_foam.hpp"

namespace {

namespace w = engine::water;

constexpr std::uint32_t k_n = 64; // a small window for the tests

float at(const std::vector<float>& map, int i, int j) {
    return map[static_cast<std::size_t>(j) * k_n + static_cast<std::size_t>(i)];
}

// World centre of texel (i, j) of the window at `origin`.
glm::vec2 centre(glm::ivec2 origin, int i, int j) {
    return (glm::vec2(origin + glm::ivec2(i, j)) + 0.5F) * w::k_wake_foam_texel_m;
}

w::WakeStamps point_stamp(glm::vec2 p, float half_width, float intensity) {
    w::WakeStamps s;
    const w::WakeSegment seg{p, p, half_width, intensity};
    w::add_wake_body(s, std::span(&seg, 1));
    return s;
}

} // namespace

TEST(WakeFoam, RecentringKeepsFoamInPlaceAndClearsTheExposedStrip) {
    const glm::ivec2 o0(100, -40);
    std::vector<float> map(k_n * k_n, 0.0F);
    // A blob at texel (20, 30) of the first window.
    w::wake_foam_update({}, o0, map, o0, k_n, 1.0F, point_stamp(centre(o0, 20, 30), 0.6F, 1.0F));
    ASSERT_GT(at(map, 20, 30), 0.9F);
    // Move the window 7 texels in +x and 3 in -z, no decay, no stamps.
    const glm::ivec2 o1 = o0 + glm::ivec2(7, -3);
    std::vector<float> moved(k_n * k_n, -1.0F);
    w::wake_foam_update(map, o0, moved, o1, k_n, 1.0F, w::WakeStamps{});
    // The blob is the same world texel: (20 - 7, 30 + 3), with the same value.
    for (int dj = -3; dj <= 3; ++dj) {
        for (int di = -3; di <= 3; ++di) {
            EXPECT_EQ(at(moved, 13 + di, 33 + dj), at(map, 20 + di, 30 + dj));
        }
    }
    // The strips the old window did not cover are exactly clear.
    for (int j = 0; j < static_cast<int>(k_n); ++j) {
        for (int i = static_cast<int>(k_n) - 7; i < static_cast<int>(k_n); ++i) EXPECT_EQ(at(moved, i, j), 0.0F);
    }
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < static_cast<int>(k_n); ++i) EXPECT_EQ(at(moved, i, j), 0.0F);
    }
    // Moving away beyond the window and back loses the blob (it left the map).
    const glm::ivec2 far = o0 + glm::ivec2(static_cast<int>(k_n) + 5, 0);
    std::vector<float> away(k_n * k_n, 0.0F);
    std::vector<float> back(k_n * k_n, 0.0F);
    w::wake_foam_update(map, o0, away, far, k_n, 1.0F, w::WakeStamps{});
    w::wake_foam_update(away, far, back, o0, k_n, 1.0F, w::WakeStamps{});
    EXPECT_EQ(*std::max_element(back.begin(), back.end()), 0.0F);
}

TEST(WakeFoam, DecayIsFrameRateIndependent) {
    const glm::ivec2 o(0, 0);
    std::vector<float> start(k_n * k_n, 0.0F);
    w::wake_foam_update({}, o, start, o, k_n, 1.0F, point_stamp(centre(o, 32, 32), 2.0F, 1.0F));
    const float tau = 2.5F;
    const auto run = [&](int fps, float seconds) {
        std::vector<float> a = start;
        std::vector<float> b(k_n * k_n, 0.0F);
        const float decay = w::wake_foam_decay(1.0F / static_cast<float>(fps), tau);
        const int frames = static_cast<int>(std::lround(seconds * static_cast<float>(fps)));
        for (int f = 0; f < frames; ++f) {
            w::wake_foam_update(a, o, b, o, k_n, decay, w::WakeStamps{});
            std::swap(a, b);
        }
        return a;
    };
    const std::vector<float> slow = run(30, 2.0F);
    const std::vector<float> fast = run(144, 2.0F);
    const float want = at(start, 32, 32) * std::exp(-2.0F / tau);
    EXPECT_NEAR(at(slow, 32, 32), want, 1e-5F);
    EXPECT_NEAR(at(fast, 32, 32), want, 1e-5F);
    for (std::size_t k = 0; k < slow.size(); ++k) EXPECT_NEAR(slow[k], fast[k], 1e-5F) << k;
    // The factor's edge cases.
    EXPECT_EQ(w::wake_foam_decay(0.0F, tau), 1.0F);
    EXPECT_EQ(w::wake_foam_decay(0.1F, 0.0F), 0.0F);
}

TEST(WakeFoam, SteadyStampHoldsItsLevelAtAnyFrameRate) {
    // Max-blending: an emitter that keeps stamping holds exactly its level,
    // however many frames decayed in between.
    const glm::ivec2 o(-32, -32);
    const w::WakeStamps s = point_stamp(glm::vec2(0.125F, 0.125F), 1.0F, 0.7F);
    for (const float decay : {w::wake_foam_decay(1.0F / 30.0F, 2.5F), w::wake_foam_decay(1.0F / 144.0F, 2.5F)}) {
        std::vector<float> a(k_n * k_n, 0.0F);
        std::vector<float> b(k_n * k_n, 0.0F);
        for (int f = 0; f < 50; ++f) {
            w::wake_foam_update(a, o, b, o, k_n, decay, s);
            std::swap(a, b);
        }
        EXPECT_FLOAT_EQ(at(a, 32, 32), 0.7F); // the texel centred on the stamp
    }
}

TEST(WakeFoam, StampProfileFallsOffWithSquaredDistance) {
    w::WakeStamps s;
    const w::WakeSegment seg{glm::vec2(0.0F), glm::vec2(4.0F, 0.0F), 1.0F, 0.8F};
    w::add_wake_body(s, std::span(&seg, 1));
    EXPECT_FLOAT_EQ(w::wake_stamp_at(s, glm::vec2(2.0F, 0.0F)), 0.8F);          // on the segment
    EXPECT_NEAR(w::wake_stamp_at(s, glm::vec2(2.0F, 0.5F)), 0.8F * 0.75F, 1e-6F); // 1 - (1/2)^2
    EXPECT_EQ(w::wake_stamp_at(s, glm::vec2(2.0F, 1.0F)), 0.0F);                // at the half width
    EXPECT_NEAR(w::wake_stamp_at(s, glm::vec2(-0.5F, 0.0F)), 0.8F * 0.75F, 1e-6F); // a round end cap
    EXPECT_EQ(w::wake_stamp_at(s, glm::vec2(9.0F, 9.0F)), 0.0F);                // outside the bounds
    // Two hulls: the stronger stamp wins where they overlap.
    const w::WakeSegment strong{glm::vec2(2.0F, 0.2F), glm::vec2(2.0F, 0.2F), 1.0F, 1.0F};
    w::add_wake_body(s, std::span(&strong, 1));
    EXPECT_NEAR(w::wake_stamp_at(s, glm::vec2(2.0F, 0.2F)), 1.0F, 1e-6F);
    EXPECT_EQ(s.bodies.size(), 2U);
}

TEST(WakeFoam, JunkAndExcessStampsAreDropped) {
    w::WakeStamps s;
    const w::WakeSegment junk[] = {{glm::vec2(std::nanf(""), 0.0F), glm::vec2(1.0F), 1.0F, 1.0F},
                                   {glm::vec2(0.0F), glm::vec2(1.0F), 0.0F, 1.0F},
                                   {glm::vec2(0.0F), glm::vec2(1.0F), 1.0F, 0.0F},
                                   {glm::vec2(0.0F), glm::vec2(1.0F), INFINITY, 1.0F}};
    w::add_wake_body(s, junk);
    EXPECT_TRUE(s.empty());
    EXPECT_TRUE(s.bodies.empty()); // a hull with nothing left adds no body
    // Intensities clamp to 1; the caps hold.
    std::vector<w::WakeSegment> many(w::k_wake_max_segments + 100, w::WakeSegment{glm::vec2(0.0F), glm::vec2(1.0F), 1.0F, 3.0F});
    w::add_wake_body(s, many);
    EXPECT_EQ(s.segments.size(), w::k_wake_max_segments);
    EXPECT_EQ(s.segments.front().k.z, 1.0F);
    for (std::uint32_t b = 0; b < w::k_wake_max_bodies + 10; ++b) w::add_wake_body(s, std::span(many.data(), 1));
    EXPECT_LE(s.bodies.size(), w::k_wake_max_bodies);
}

TEST(WakeFoam, WindowFollowsTheCameraByWholeTexels) {
    const auto half = static_cast<int>(w::k_wake_foam_resolution / 2);
    EXPECT_EQ(w::wake_foam_origin(glm::vec2(0.0F)), glm::ivec2(-half));
    EXPECT_EQ(w::wake_foam_origin(glm::vec2(0.2F, -0.1F)), glm::ivec2(-half, -half - 1));
    EXPECT_EQ(w::wake_foam_origin(glm::vec2(0.25F, 0.0F)), glm::ivec2(-half + 1, -half));
    // Far out and non-finite cameras stay in int range.
    const glm::ivec2 far = w::wake_foam_origin(glm::vec2(1.0e12F, -1.0e12F));
    EXPECT_GT(far.x, 0);
    EXPECT_LT(far.y, 0);
}

TEST(WakeFoam, TileBinsGiveTheSameStampsAsTestingEveryHull) {
    // Hulls of every size, overlapping, across tile borders, half off the
    // window and wholly off it; stamping a texel from its tile's list (what
    // the GPU does) must give exactly wake_stamp_at's value everywhere.
    w::WakeStamps s;
    const auto add = [&](std::initializer_list<w::WakeSegment> segs) {
        w::add_wake_body(s, std::span(segs.begin(), segs.size()));
    };
    add({{glm::vec2(-2.0F, -1.0F), glm::vec2(1.0F, 0.5F), 0.8F, 0.9F},
         {glm::vec2(1.0F, 0.5F), glm::vec2(1.5F, 2.0F), 0.6F, 0.7F}});
    add({{glm::vec2(0.0F), glm::vec2(2.0F, -1.5F), 1.0F, 0.6F}});
    add({{glm::vec2(6.6F, 3.0F), glm::vec2(9.0F, 4.0F), 1.2F, 1.0F}});  // across the window's +x edge
    add({{glm::vec2(30.0F), glm::vec2(31.0F), 0.5F, 1.0F}});            // off the window
    add({{glm::vec2(-3.99F, 2.01F), glm::vec2(-3.99F, 2.01F), 0.13F, 0.8F}}); // about a texel, on a tile edge
    const glm::ivec2 origin(-24, -30);
    constexpr std::uint32_t tile = 8;
    w::WakeTiles bins;
    w::bin_wake_bodies(s, origin, k_n, tile, bins);
    ASSERT_EQ(bins.per_side, k_n / tile);
    ASSERT_EQ(bins.ranges.size(), static_cast<std::size_t>(bins.per_side) * bins.per_side);
    int mismatches = 0;
    float peak = 0.0F;
    for (int j = 0; j < static_cast<int>(k_n); ++j) {
        for (int i = 0; i < static_cast<int>(k_n); ++i) {
            const glm::vec2 p = centre(origin, i, j);
            const glm::uvec2 r = bins.ranges[static_cast<std::size_t>(static_cast<std::uint32_t>(j) / tile) * bins.per_side +
                                             static_cast<std::uint32_t>(i) / tile];
            w::WakeStamps only;
            only.segments = s.segments;
            for (std::uint32_t e = r.x; e < r.x + r.y; ++e) only.bodies.push_back(s.bodies[bins.bodies[e]]);
            const float want = w::wake_stamp_at(s, p);
            peak = std::max(peak, want);
            if (w::wake_stamp_at(only, p) != want) ++mismatches;
        }
    }
    EXPECT_GT(peak, 0.9F);
    EXPECT_EQ(mismatches, 0);
    // The off-window hull is in no tile; the small one in at most four.
    int off = 0;
    int small = 0;
    for (const std::uint32_t b : bins.bodies) {
        off += b == 3 ? 1 : 0;
        small += b == 4 ? 1 : 0;
    }
    EXPECT_EQ(off, 0);
    EXPECT_GE(small, 1);
    EXPECT_LE(small, 4);
    // No stamps: every tile empty.
    w::bin_wake_bodies(w::WakeStamps{}, origin, k_n, tile, bins);
    for (const glm::uvec2& r : bins.ranges) EXPECT_EQ(r.y, 0U);
    EXPECT_TRUE(bins.bodies.empty());
}
