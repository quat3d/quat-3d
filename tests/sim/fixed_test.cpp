// Fix32 / FixVec2 arithmetic (ROADMAP G21.0, docs/design/rts.md §4.3): every
// rounding rule the header documents, checked against exact references.

#include <cmath>
#include <cstdint>
#include <limits>

#include <gtest/gtest.h>

#include "engine/sim/fixed.hpp"
#include "engine/sim/rng.hpp"

namespace s = engine::sim;
using s::Fix32;
using s::FixVec2;

namespace {

Fix32 raw(std::int32_t r) { return Fix32::from_raw(r); }

} // namespace

TEST(SimFixed, IntegersAndRatios) {
    EXPECT_EQ(Fix32::from_int(3).raw(), 3 * 65536);
    EXPECT_EQ(Fix32::from_int(-7).raw(), -7 * 65536);
    EXPECT_EQ(Fix32::ratio(1, 2).raw(), 32768);
    EXPECT_EQ(Fix32::ratio(42, 10).raw(), 275251);   // 4.2 * 65536 = 275251.2, toward zero
    EXPECT_EQ(Fix32::ratio(-42, 10).raw(), -275251); // toward zero, not floor
    EXPECT_EQ(Fix32::ratio(1, 3).raw(), 21845);
    EXPECT_EQ(Fix32::from_int(5).floor_int(), 5);
    EXPECT_EQ(Fix32::ratio(-1, 2).floor_int(), -1);
    EXPECT_EQ(Fix32::ratio(5, 2).round_int(), 3);
    EXPECT_EQ(Fix32::ratio(-5, 2).round_int(), -2); // ties toward +infinity
    EXPECT_EQ(Fix32::ratio(-26, 10).round_int(), -3);
}

TEST(SimFixed, AddSubNegAreExact) {
    EXPECT_EQ((Fix32::from_int(2) + Fix32::ratio(1, 4)).raw(), 2 * 65536 + 16384);
    EXPECT_EQ((Fix32::from_int(2) - Fix32::from_int(5)).raw(), -3 * 65536);
    EXPECT_EQ((-Fix32::from_int(2)).raw(), -2 * 65536);
    Fix32 a = Fix32::from_int(1);
    a += Fix32::from_int(2);
    a -= Fix32::ratio(1, 2);
    EXPECT_EQ(a.raw(), 5 * 32768);
}

// mul rounds to nearest with ties away from zero; with both raws below 2^26
// the product is below 2^52, so double computes the exact reference.
TEST(SimFixed, MulMatchesExactReference) {
    EXPECT_EQ((Fix32::from_int(3) * Fix32::ratio(1, 2)).raw(), 3 * 32768);
    EXPECT_EQ((raw(1) * raw(32768)).raw(), 1);   // 0.5 LSB rounds away from zero
    EXPECT_EQ((raw(-1) * raw(32768)).raw(), -1); // ... symmetrically
    EXPECT_EQ((raw(1) * raw(32767)).raw(), 0);
    EXPECT_EQ((raw(-1) * raw(32767)).raw(), 0);
    s::SimRng rng(7);
    for (int i = 0; i < 200000; ++i) {
        const std::int32_t a = rng.range(-(1 << 26), 1 << 26);
        const std::int32_t b = rng.range(-(1 << 26), 1 << 26);
        const double exact = static_cast<double>(a) * static_cast<double>(b) / 65536.0;
        const auto expected = static_cast<std::int64_t>(std::round(exact)); // ties away from zero
        if (expected < std::numeric_limits<std::int32_t>::min() || expected > std::numeric_limits<std::int32_t>::max()) {
            continue;
        }
        ASSERT_EQ((raw(a) * raw(b)).raw(), expected) << a << " * " << b;
        ASSERT_EQ((raw(-a) * raw(b)).raw(), -expected) << "sign symmetry";
        ASSERT_EQ((raw(b) * raw(a)).raw(), expected) << "commutative";
    }
}

// div rounds toward zero on magnitudes. With |b| < 2^20 a non-integer
// quotient is at least 2^-20 away from an integer, far more than double's
// error, so trunc of the double quotient is the exact reference.
TEST(SimFixed, DivMatchesExactReference) {
    EXPECT_EQ((Fix32::from_int(1) / Fix32::from_int(3)).raw(), 21845);
    EXPECT_EQ((Fix32::from_int(-1) / Fix32::from_int(3)).raw(), -21845);
    EXPECT_EQ((Fix32::from_int(1) / Fix32::from_int(-3)).raw(), -21845);
    EXPECT_EQ((Fix32::from_int(-1) / Fix32::from_int(-3)).raw(), 21845);
    EXPECT_EQ((Fix32::from_int(7) / Fix32::ratio(1, 2)).raw(), 14 * 65536);
    s::SimRng rng(11);
    for (int i = 0; i < 200000; ++i) {
        const std::int32_t a = rng.range(-(1 << 30), 1 << 30);
        std::int32_t b = rng.range(-(1 << 20) + 1, (1 << 20) - 1);
        if (b == 0) b = 1;
        const double q = static_cast<double>(a) * 65536.0 / static_cast<double>(b);
        if (std::abs(q) >= 2147483647.0) continue;
        const auto expected = static_cast<std::int64_t>(std::trunc(q));
        ASSERT_EQ((raw(a) / raw(b)).raw(), expected) << a << " / " << b;
        ASSERT_EQ((raw(-a) / raw(b)).raw(), -expected) << "sign symmetry";
    }
}

TEST(SimFixed, IntegerScalingIsExact) {
    EXPECT_EQ((Fix32::ratio(3, 4) * 3).raw(), 3 * 49152);
    EXPECT_EQ((-2 * Fix32::ratio(1, 3)).raw(), -2 * 21845);
}

TEST(SimFixed, MinMaxClampAbs) {
    const Fix32 a = Fix32::from_int(-2);
    const Fix32 b = Fix32::from_int(3);
    EXPECT_EQ(s::min(a, b), a);
    EXPECT_EQ(s::max(a, b), b);
    EXPECT_EQ(s::abs(a), Fix32::from_int(2));
    EXPECT_EQ(s::clamp(Fix32::from_int(5), a, b), b);
    EXPECT_EQ(s::clamp(Fix32::from_int(-5), a, b), a);
    EXPECT_LT(a, b);
    EXPECT_EQ(Fix32::max().raw(), std::numeric_limits<std::int32_t>::max());
}

TEST(SimFixed, IsqrtFloorIsExact) {
    for (std::uint64_t n = 0; n < (1U << 20U); ++n) {
        const std::uint64_t r = s::isqrt_floor(n);
        ASSERT_LE(r * r, n);
        ASSERT_GT((r + 1) * (r + 1), n);
    }
    s::SimRng rng(3);
    for (int i = 0; i < 100000; ++i) {
        const std::uint64_t n = (static_cast<std::uint64_t>(rng.next_u32()) << 32U) | rng.next_u32();
        const std::uint64_t r = s::isqrt_floor(n);
        ASSERT_LE(r * r, n);
        // (r + 1)^2 may exceed 2^64 only when r == 2^32 - 1.
        if (r < 0xFFFFFFFFULL) {
            ASSERT_GT((r + 1) * (r + 1), n);
        }
    }
    EXPECT_EQ(s::isqrt_floor(0xFFFFFFFFFFFFFFFFULL), 0xFFFFFFFFU);
    EXPECT_EQ(s::isqrt_floor(0xFFFFFFFE00000001ULL), 0xFFFFFFFFU); // (2^32 - 1)^2
    EXPECT_EQ(s::isqrt_floor(0xFFFFFFFE00000000ULL), 0xFFFFFFFEU);
}

TEST(SimFixed, IsqrtRoundsToNearest) {
    EXPECT_EQ(s::isqrt_round(0), 0U);
    EXPECT_EQ(s::isqrt_round(2), 1U);  // 1.414
    EXPECT_EQ(s::isqrt_round(3), 2U);  // 1.732
    EXPECT_EQ(s::isqrt_round(6), 2U);  // 2.449
    EXPECT_EQ(s::isqrt_round(7), 3U);  // 2.646
    EXPECT_EQ(s::isqrt_round(0xFFFFFFFFFFFFFFFFULL), 0xFFFFFFFFU); // saturates
    for (std::uint64_t n = 0; n < (1U << 18U); ++n) {
        const std::uint64_t r = s::isqrt_round(n);
        // |r - sqrt(n)| <= 1/2  <=>  (r - 1/2)^2 <= n <= (r + 1/2)^2
        ASSERT_LE(4 * r * r - 4 * r + 1, 4 * n + (r == 0 ? 1 : 0)) << n;
        ASSERT_GE(4 * r * r + 4 * r + 1, 4 * n) << n;
    }
}

TEST(SimFixed, Sqrt) {
    EXPECT_EQ(s::sqrt(Fix32::from_int(4)), Fix32::from_int(2));
    EXPECT_EQ(s::sqrt(Fix32::from_int(9)), Fix32::from_int(3));
    EXPECT_EQ(s::sqrt(Fix32::ratio(1, 4)), Fix32::ratio(1, 2));
    EXPECT_EQ(s::sqrt(Fix32::from_int(2)).raw(), 92682); // 1.41421356 * 65536 = 92681.9
    EXPECT_EQ(s::sqrt(Fix32::zero()), Fix32::zero());
    EXPECT_EQ(s::sqrt(Fix32::max()).raw(), 11863283); // sqrt(32768) * 65536
}

TEST(SimFixed, VectorProductsAreExact) {
    const FixVec2 a{Fix32::from_int(3), Fix32::from_int(4)};
    const FixVec2 b{Fix32::from_int(-2), Fix32::ratio(1, 2)};
    constexpr std::int64_t k_one_q32 = std::int64_t{1} << 32;
    EXPECT_EQ(s::dot_q32(a, b), -4 * k_one_q32);
    EXPECT_EQ(s::cross_q32(a, b), (3 * k_one_q32 / 2) + 8 * k_one_q32);
    EXPECT_EQ(s::length_sq_q32(a), static_cast<std::uint64_t>(25 * k_one_q32));
    EXPECT_EQ(s::dot(a, b), Fix32::from_int(-4));
    EXPECT_EQ(s::length(a), Fix32::from_int(5));
    const FixVec2 n = s::normalized(a);
    EXPECT_EQ(n.x, Fix32::ratio(3, 5));
    EXPECT_EQ(n.y, Fix32::ratio(4, 5));
    EXPECT_EQ(s::normalized(FixVec2{}), FixVec2{});
    EXPECT_EQ((a + b), (FixVec2{Fix32::from_int(1), Fix32::ratio(9, 2)}));
    EXPECT_EQ((a - b), (FixVec2{Fix32::from_int(5), Fix32::ratio(7, 2)}));
    EXPECT_EQ((a * Fix32::ratio(1, 2)), (FixVec2{Fix32::ratio(3, 2), Fix32::from_int(2)}));
    EXPECT_EQ((a * 2), (FixVec2{Fix32::from_int(6), Fix32::from_int(8)}));
}

TEST(SimFixed, LengthOfLargeVectors) {
    // A 4 km map's diagonal fits easily; the limit is 16 384 per component.
    const FixVec2 v{Fix32::from_int(16000), Fix32::from_int(-16000)};
    EXPECT_EQ(s::length(v).raw(), 1482910400); // 16000 * sqrt(2) * 65536 = 1482910400.38
    const FixVec2 tiny{Fix32::epsilon(), Fix32::zero()};
    EXPECT_EQ(s::length(tiny), Fix32::epsilon());
    EXPECT_EQ(s::normalized(tiny), (FixVec2{Fix32::one(), Fix32::zero()}));
}
