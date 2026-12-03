// The fixed-tick accumulator (ROADMAP G21.0, docs/design/rts.md §4.1).

#include <cstdint>

#include <gtest/gtest.h>

#include "engine/sim/tick_scheduler.hpp"

namespace s = engine::sim;

TEST(SimTickScheduler, SixtyFramesPerSecondTicksEveryThirdFrame) {
    s::TickScheduler t(20);
    std::uint32_t ticks = 0;
    // 60 frames of 1/60 s (16 667 us, the remainder carries).
    for (int f = 0; f < 60; ++f) ticks += t.advance(f % 3 == 2 ? 16666 : 16667);
    EXPECT_EQ(ticks, 20U);
    EXPECT_EQ(t.alpha(), s::Fix32::zero());
}

TEST(SimTickScheduler, AlphaIsTheFractionOfTheNextTick) {
    s::TickScheduler t(20);
    EXPECT_EQ(t.advance(25000), 0U); // half a tick
    EXPECT_EQ(t.alpha(), s::Fix32::ratio(1, 2));
    EXPECT_EQ(t.advance(37500), 1U); // 1.25 ticks in total
    EXPECT_EQ(t.alpha(), s::Fix32::ratio(1, 4));
}

TEST(SimTickScheduler, SpeedScalesTimeNotTheTick) {
    s::TickScheduler t(20);
    t.set_speed(s::Fix32::from_int(2));
    EXPECT_EQ(t.advance(50000), 2U);
    t.set_speed(s::Fix32::ratio(1, 2));
    EXPECT_EQ(t.advance(50000), 0U);
    EXPECT_EQ(t.advance(50000), 1U);
    t.set_speed(s::Fix32::from_int(1000));
    EXPECT_EQ(t.speed(), s::Fix32::from_int(16)); // clamped
}

TEST(SimTickScheduler, PauseAndHitches) {
    s::TickScheduler t(20);
    t.set_paused(true);
    EXPECT_EQ(t.advance(1000000), 0U);
    t.set_paused(false);
    // A 2 s hitch runs at most four ticks; the surplus is dropped.
    EXPECT_EQ(t.advance(2000000), s::TickScheduler::k_max_ticks_per_advance);
    EXPECT_EQ(t.advance(0), 0U);
    EXPECT_EQ(t.advance(-5000), 0U);
}

TEST(SimTickScheduler, OtherRates) {
    s::TickScheduler t(30);
    std::uint32_t ticks = 0;
    for (int f = 0; f < 144; ++f) ticks += t.advance(f % 9 < 4 ? 6945 : 6944); // exactly 1 s at 144 Hz
    EXPECT_EQ(ticks, 30U);
}
