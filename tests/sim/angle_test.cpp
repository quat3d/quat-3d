// Angle16, table sin / cos and CORDIC atan2 (ROADMAP G21.0,
// docs/design/rts.md §4.3): checked against the C library, which only the
// tests may call (tests/sim/sim_rules_test.cpp).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include <gtest/gtest.h>

#include "engine/sim/angle.hpp"
#include "engine/sim/rng.hpp"

namespace s = engine::sim;
using s::Angle16;
using s::Fix32;

namespace {

constexpr double k_pi = 3.14159265358979323846;

double radians(Angle16 a) { return static_cast<double>(a.raw()) * 2.0 * k_pi / 65536.0; }

// The distance between two angles in units, the short way round.
int angle_distance(Angle16 a, Angle16 b) { return std::abs(static_cast<int>((a - b).signed_raw())); }

} // namespace

TEST(SimAngle, DegreesAndTurns) {
    EXPECT_EQ(Angle16::from_degrees(0).raw(), 0);
    EXPECT_EQ(Angle16::from_degrees(90).raw(), 16384);
    EXPECT_EQ(Angle16::from_degrees(180).raw(), 32768);
    EXPECT_EQ(Angle16::from_degrees(-90).raw(), 49152);
    EXPECT_EQ(Angle16::from_degrees(360).raw(), 0);
    EXPECT_EQ(Angle16::from_degrees(450).raw(), 16384);
    EXPECT_EQ(Angle16::from_degrees(45).raw(), 8192);
    EXPECT_EQ(Angle16::from_degrees(1).raw(), 182);              // 182.04
    EXPECT_EQ(Angle16::from_degrees(-1).raw(), 65536 - 182);
    EXPECT_EQ(Angle16::from_turns(1, 3).raw(), 21845);
    EXPECT_EQ(Angle16::from_degrees(-180).signed_raw(), -32768);
    EXPECT_EQ(Angle16::from_degrees(-45).signed_raw(), -8192);
}

TEST(SimAngle, ArithmeticWraps) {
    EXPECT_EQ(Angle16::from_degrees(270) + Angle16::from_degrees(180), Angle16::from_degrees(90));
    EXPECT_EQ(Angle16::from_degrees(10) - Angle16::from_degrees(30), Angle16::from_degrees(-20));
    EXPECT_EQ(-Angle16::from_degrees(90), Angle16::from_degrees(270));
    EXPECT_EQ(s::turn_between(Angle16::from_degrees(350), Angle16::from_degrees(10)), 3640); // +20°: 1820 - 63716 + 65536
    EXPECT_EQ(s::turn_between(Angle16::from_degrees(10), Angle16::from_degrees(350)), -3640);
}

// The committed table equals sin rounded to Q16.16 (the generator's rule),
// so a regenerated table can never drift silently.
TEST(SimAngle, TableMatchesTheLibrary) {
    for (std::uint32_t i = 0; i <= 1024; ++i) {
        // Table entry i sits at angle 16 * i units.
        const Angle16 a = Angle16::from_raw(static_cast<std::uint16_t>((16U * i) & 0xFFFFU));
        const double exact = std::sin(static_cast<double>(i) / 1024.0 * k_pi / 2.0) * 65536.0;
        const auto expected = static_cast<std::int32_t>(std::floor(exact + 0.5));
        if (i == 1024) {
            EXPECT_EQ(s::sin(Angle16::from_degrees(90)).raw(), expected);
        } else {
            ASSERT_EQ(s::sin(a).raw(), expected) << "entry " << i;
        }
    }
}

TEST(SimAngle, SinCosAreAccurateEverywhere) {
    int worst = 0;
    for (std::uint32_t r = 0; r < 65536U; ++r) {
        const Angle16 a = Angle16::from_raw(static_cast<std::uint16_t>(r));
        const double sx = std::sin(radians(a)) * 65536.0;
        const double cx = std::cos(radians(a)) * 65536.0;
        const int es = static_cast<int>(std::lround(std::abs(s::sin(a).raw() - sx)));
        const int ec = static_cast<int>(std::lround(std::abs(s::cos(a).raw() - cx)));
        worst = std::max({worst, es, ec});
    }
    EXPECT_LE(worst, 1) << "sin / cos are within 1/65536 of the true value";
}

TEST(SimAngle, SinCosSymmetriesAreExact) {
    EXPECT_EQ(s::sin(Angle16::from_degrees(0)), Fix32::zero());
    EXPECT_EQ(s::sin(Angle16::from_degrees(90)), Fix32::one());
    EXPECT_EQ(s::sin(Angle16::from_degrees(180)), Fix32::zero());
    EXPECT_EQ(s::sin(Angle16::from_degrees(270)), -Fix32::one());
    EXPECT_EQ(s::cos(Angle16::from_degrees(0)), Fix32::one());
    EXPECT_EQ(s::cos(Angle16::from_degrees(180)), -Fix32::one());
    for (std::uint32_t r = 0; r < 65536U; r += 7U) {
        const Angle16 a = Angle16::from_raw(static_cast<std::uint16_t>(r));
        ASSERT_EQ(s::sin(-a), -s::sin(a)) << r;
        ASSERT_EQ(s::cos(-a), s::cos(a)) << r;
        ASSERT_EQ(s::sin(a + Angle16::from_degrees(180)), -s::sin(a)) << r;
        ASSERT_EQ(s::cos(a), s::sin(a + Angle16::from_degrees(90))) << r;
    }
}

TEST(SimAngle, Atan2Axes) {
    const Fix32 one = Fix32::one();
    const Fix32 zero = Fix32::zero();
    EXPECT_EQ(s::atan2(zero, zero).raw(), 0);
    EXPECT_EQ(s::atan2(zero, one).raw(), 0);
    EXPECT_EQ(s::atan2(one, zero).raw(), 16384);
    EXPECT_EQ(s::atan2(zero, -one).raw(), 32768);
    EXPECT_EQ(s::atan2(-one, zero).raw(), 49152);
    EXPECT_EQ(s::atan2(one, one).raw(), 8192);
    EXPECT_EQ(s::atan2(-one, -one).raw(), 40960);
    EXPECT_EQ(s::atan2_raw(1, -1).raw(), 24576);
    EXPECT_EQ(s::atan2_raw(-1, 1).raw(), 57344);
}

TEST(SimAngle, Atan2MatchesTheLibrary) {
    s::SimRng rng(5);
    int worst = 0;
    for (int i = 0; i < 200000; ++i) {
        // Magnitudes from 1 up to the whole int32 range.
        const int bits = static_cast<int>(rng.range(1, 31));
        const std::int32_t lim = bits == 31 ? 0x7FFFFFFF : (1 << bits);
        const std::int32_t y = rng.range(-lim, lim);
        const std::int32_t x = rng.range(-lim, lim);
        if (x == 0 && y == 0) continue;
        double turns = std::atan2(static_cast<double>(y), static_cast<double>(x)) / (2.0 * k_pi);
        if (turns < 0.0) turns += 1.0;
        const auto expected = static_cast<std::uint16_t>(static_cast<std::uint32_t>(std::lround(turns * 65536.0)) & 0xFFFFU);
        worst = std::max(worst, angle_distance(s::atan2_raw(y, x), Angle16::from_raw(expected)));
    }
    EXPECT_LE(worst, 1) << "atan2 is within one Angle16 unit";
}

TEST(SimAngle, Atan2InvertsSinCos) {
    for (std::uint32_t r = 0; r < 65536U; ++r) {
        const Angle16 a = Angle16::from_raw(static_cast<std::uint16_t>(r));
        ASSERT_LE(angle_distance(s::heading(s::direction(a)), a), 2) << r;
    }
}

TEST(SimAngle, Atan2ExtremeInputs) {
    constexpr std::int64_t k_max = 0x7FFFFFFFFFFFFFFFLL;
    constexpr std::int64_t k_min = -k_max - 1;
    EXPECT_EQ(s::atan2_raw(0, k_min).raw(), 32768);
    EXPECT_EQ(s::atan2_raw(k_min, 0).raw(), 49152);
    EXPECT_EQ(s::atan2_raw(k_max, k_max).raw(), 8192);
    EXPECT_EQ(s::atan2_raw(k_min, k_min).raw(), 40960);
    EXPECT_EQ(s::atan2_raw(1, k_max).raw(), 0);
}

TEST(SimAngle, Rotate) {
    const s::FixVec2 east{Fix32::from_int(10), Fix32::zero()};
    EXPECT_EQ(s::rotate(east, Angle16::from_degrees(90)), (s::FixVec2{Fix32::zero(), Fix32::from_int(10)}));
    EXPECT_EQ(s::rotate(east, Angle16::from_degrees(180)), (s::FixVec2{Fix32::from_int(-10), Fix32::zero()}));
    // 30° is 5461 units (29.998°); 10 * cos / sin of that, within 10 LSB.
    const Angle16 a30 = Angle16::from_degrees(30);
    const s::FixVec2 r = s::rotate(east, a30);
    EXPECT_NEAR(r.x.raw(), 10.0 * std::cos(radians(a30)) * 65536.0, 10.0);
    EXPECT_NEAR(r.y.raw(), 10.0 * std::sin(radians(a30)) * 65536.0, 10.0);
    EXPECT_EQ(s::direction(Angle16::from_degrees(90)), (s::FixVec2{Fix32::zero(), Fix32::one()}));
}
