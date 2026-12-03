// The simulation RNG (ROADMAP G21.0, docs/design/rts.md §4.6): PCG32 as
// specified by its reference implementation, plus unbiased bounded draws.

#include <array>
#include <cstdint>

#include <gtest/gtest.h>

#include "engine/sim/rng.hpp"

namespace s = engine::sim;

// pcg32-demo (github.com/imneme/pcg-c-basic) seeds pcg32_srandom_r(&rng, 42,
// 54) and prints these first six outputs.
TEST(SimRng, MatchesTheReferenceGenerator) {
    s::SimRng rng(42U, 54U);
    constexpr std::array<std::uint32_t, 6> k_expected = {0xa15c02b7U, 0x7b47f409U, 0xba1d3330U,
                                                         0x83d2f293U, 0xbfa4784bU, 0xcbed606eU};
    for (const std::uint32_t e : k_expected) EXPECT_EQ(rng.next_u32(), e);
}

TEST(SimRng, StateRoundTrips) {
    s::SimRng a(1234U);
    for (int i = 0; i < 17; ++i) (void)a.next_u32();
    s::SimRng b = s::SimRng::from_state(a.state(), a.increment());
    EXPECT_EQ(a, b);
    for (int i = 0; i < 100; ++i) ASSERT_EQ(a.next_u32(), b.next_u32());
}

TEST(SimRng, SeedsAndStreamsDiffer) {
    s::SimRng a(1U);
    s::SimRng b(2U);
    s::SimRng c(1U, 99U);
    const std::uint32_t va = a.next_u32();
    EXPECT_NE(va, b.next_u32());
    EXPECT_NE(va, c.next_u32());
}

TEST(SimRng, BoundedDrawsStayInRangeAndAreUniform) {
    s::SimRng rng(9U);
    EXPECT_EQ(rng.below(0U), 0U);
    EXPECT_EQ(rng.below(1U), 0U);
    std::array<int, 6> counts{};
    constexpr int k_draws = 600000;
    for (int i = 0; i < k_draws; ++i) {
        const std::uint32_t v = rng.below(6U);
        ASSERT_LT(v, 6U);
        ++counts[v];
    }
    for (const int c : counts) {
        EXPECT_NEAR(c, k_draws / 6, 1500); // about 5 sigma
    }
    for (int i = 0; i < 10000; ++i) {
        const std::int32_t v = rng.range(-3, 4);
        ASSERT_GE(v, -3);
        ASSERT_LE(v, 4);
    }
    EXPECT_EQ(rng.range(5, 5), 5);
    EXPECT_EQ(rng.range(5, 2), 5);
    (void)rng.range(INT32_MIN, INT32_MAX); // the whole range is allowed
    EXPECT_TRUE(rng.chance(3U, 3U));
    EXPECT_FALSE(rng.chance(0U, 3U));
    for (int i = 0; i < 1000; ++i) {
        const s::Fix32 u = rng.unit();
        ASSERT_GE(u, s::Fix32::zero());
        ASSERT_LT(u, s::Fix32::one());
    }
}

// Lemire's method must reject the biased low products: with a bound just
// above 2^31, half of the 2^32 outputs fall in the rejection zone, so a
// biased implementation shows up as a skewed mean.
TEST(SimRng, LargeBoundsAreUnbiased) {
    s::SimRng rng(77U);
    constexpr std::uint32_t k_bound = 0x80000001U;
    std::uint64_t low_half = 0;
    constexpr int k_draws = 200000;
    for (int i = 0; i < k_draws; ++i) {
        if (rng.below(k_bound) < k_bound / 2U) ++low_half;
    }
    EXPECT_NEAR(static_cast<double>(low_half) / k_draws, 0.5, 0.01);
}
