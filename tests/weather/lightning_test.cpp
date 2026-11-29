// Lightning schedule, bolt, flash and thunder (R13.2).

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/weather/lightning.hpp"

namespace {

namespace w = engine::weather;

TEST(Lightning, ScheduleRateMatchesTheWeather) {
    const glm::vec3 anchor(0.0F, 2.0F, 0.0F);
    EXPECT_TRUE(w::strikes_between(7, 0.0F, 0.0, 3600.0, anchor, 0.0F, 1500.0F).empty());
    const auto strikes = w::strikes_between(7, 1.0F, 0.0, 3600.0, anchor, 0.0F, 1500.0F);
    // 12 a minute for an hour: 720 expected, Poisson sigma ~27.
    EXPECT_NEAR(static_cast<double>(strikes.size()), 720.0, 110.0);
    const auto half = w::strikes_between(7, 0.5F, 0.0, 3600.0, anchor, 0.0F, 1500.0F);
    EXPECT_NEAR(static_cast<double>(half.size()), 360.0, 80.0);
}

TEST(Lightning, ScheduleIsDeterministicAndWindowIndependent) {
    const glm::vec3 anchor(10.0F, 0.0F, 5.0F);
    const auto whole = w::strikes_between(42, 0.8F, 0.0, 600.0, anchor, 0.0F, 1200.0F);
    auto split = w::strikes_between(42, 0.8F, 0.0, 250.0, anchor, 0.0F, 1200.0F);
    const auto rest = w::strikes_between(42, 0.8F, 250.0, 600.0, anchor, 0.0F, 1200.0F);
    split.insert(split.end(), rest.begin(), rest.end());
    ASSERT_EQ(whole.size(), split.size());
    for (std::size_t i = 0; i < whole.size(); ++i) {
        EXPECT_EQ(whole[i].time_s, split[i].time_s);
        EXPECT_EQ(whole[i].seed, split[i].seed);
        EXPECT_EQ(whole[i].ground, split[i].ground);
    }
    for (const auto& s : whole) {
        EXPECT_GE(s.distance_m, w::k_lightning_min_distance_m - 1.0F);
        EXPECT_LE(s.distance_m, w::k_lightning_max_distance_m + 1.0F);
        EXPECT_NEAR(s.cloud.y, 1200.0F, 1e-3F);
    }
}

TEST(Lightning, BoltConnectsCloudToGroundAndBranches) {
    const w::LightningStrike s =
        w::make_strike(3, 1234, 123.4, {0.0F, 0.0F, 0.0F}, 0.0F, 1500.0F, glm::vec2(1.0F, 0.0F));
    EXPECT_GT(s.ground.x, 0.0F); // the forced bearing
    EXPECT_NEAR(s.ground.z, 0.0F, 1e-3F);
    const auto bolt = w::build_bolt(s);
    ASSERT_GT(bolt.size(), 20U);
    EXPECT_LE(bolt.size(), w::k_bolt_max_segments);
    // The main channel is one chain from the cloud to the ground.
    EXPECT_EQ(bolt.front().a, s.cloud);
    std::size_t main = 0;
    while (main + 1 < bolt.size() && bolt[main + 1].depth == 0) {
        EXPECT_EQ(bolt[main].b, bolt[main + 1].a) << main;
        ++main;
    }
    EXPECT_EQ(bolt[main].b, s.ground);
    // Branches: thinner, dimmer, each starting on an earlier segment's end.
    std::size_t branches = 0;
    for (std::size_t i = main + 1; i < bolt.size(); ++i) {
        EXPECT_GT(bolt[i].depth, 0U);
        EXPECT_LT(bolt[i].brightness, 1.0F);
        EXPECT_LT(bolt[i].width_m, bolt[0].width_m);
        if (bolt[i].depth == 1 && (i == main + 1 || bolt[i - 1].b != bolt[i].a)) ++branches;
    }
    EXPECT_GT(branches, 0U);
    // Every segment descends.
    for (const auto& seg : bolt) EXPECT_LT(seg.b.y, seg.a.y + 1e-3F);
    // Deterministic.
    const auto again = w::build_bolt(s);
    ASSERT_EQ(again.size(), bolt.size());
    for (std::size_t i = 0; i < bolt.size(); ++i) EXPECT_EQ(again[i].b, bolt[i].b);
}

TEST(Lightning, FlashPeaksAtTheFirstStrokeAndFlickers) {
    const w::LightningStrike s = w::make_strike(9, 77, 0.0, {}, 0.0F, 1000.0F);
    EXPECT_FLOAT_EQ(w::lightning_flash(s, 0.0), 1.0F);
    EXPECT_LT(w::lightning_flash(s, -0.03), 0.1F);
    EXPECT_EQ(w::lightning_flash(s, 2.0), 0.0F);
    // Several return strokes: the brightness rises again after falling.
    int rises = 0;
    float prev = 1.0F;
    for (double t = 0.001; t < 0.5; t += 0.002) {
        const float f = w::lightning_flash(s, t);
        if (f > prev + 0.05F) ++rises;
        prev = f;
    }
    EXPECT_GE(rises, 1);
    EXPECT_GT(w::lightning_glow(s, 0.1), 0.0F);
}

TEST(Lightning, ThunderFollowsTheSpeedOfSound) {
    EXPECT_NEAR(w::thunder_delay_s(3430.0F), 10.0F, 1e-4F);
    EXPECT_FLOAT_EQ(w::thunder_gain(w::k_lightning_min_distance_m), 1.0F);
    EXPECT_LT(w::thunder_gain(4000.0F), w::thunder_gain(1000.0F));
    EXPECT_GT(w::thunder_gain(4000.0F), 0.0F);
}

} // namespace
