// Floating-point conversions at the simulation's edge (ROADMAP G21.0,
// docs/design/rts.md §10.2): load-time rounding is half to even.

#include <limits>

#include <gtest/gtest.h>

#include "engine/sim/convert.hpp"

namespace s = engine::sim;
using s::Fix32;

TEST(SimConvert, FixFromDoubleRoundsHalfToEven) {
    EXPECT_EQ(s::fix_from_double(1.5)->raw(), 98304);
    EXPECT_EQ(s::fix_from_double(-2.25)->raw(), -147456);
    // Exactly half an LSB: to even.
    EXPECT_EQ(s::fix_from_double(0.5 / 65536.0)->raw(), 0);
    EXPECT_EQ(s::fix_from_double(1.5 / 65536.0)->raw(), 2);
    EXPECT_EQ(s::fix_from_double(-0.5 / 65536.0)->raw(), 0);
    EXPECT_EQ(s::fix_from_double(-1.5 / 65536.0)->raw(), -2);
    EXPECT_EQ(s::fix_from_double(0.6 / 65536.0)->raw(), 1);
    EXPECT_EQ(s::fix_from_double(4.2)->raw(), 275251);
    EXPECT_EQ(s::fix_from_double(-32768.0)->raw(), std::numeric_limits<std::int32_t>::min());
}

TEST(SimConvert, FixFromDoubleRefusesWhatDoesNotFit) {
    EXPECT_FALSE(s::fix_from_double(32768.0).has_value());
    EXPECT_FALSE(s::fix_from_double(-32769.0).has_value());
    EXPECT_FALSE(s::fix_from_double(std::numeric_limits<double>::quiet_NaN()).has_value());
    EXPECT_FALSE(s::fix_from_double(std::numeric_limits<double>::infinity()).has_value());
    EXPECT_TRUE(s::fix_from_double(32767.99998).has_value());
}

TEST(SimConvert, AngleFromDegrees) {
    EXPECT_EQ(s::angle_from_degrees(90.0)->raw(), 16384);
    EXPECT_EQ(s::angle_from_degrees(-90.0)->raw(), 49152);
    EXPECT_EQ(s::angle_from_degrees(720.0 + 45.0)->raw(), 8192);
    EXPECT_EQ(s::angle_from_degrees(359.9999)->raw(), 0); // rounds up to a full turn, wrapped
    EXPECT_EQ(s::angle_from_degrees(1.0)->raw(), 182);
    EXPECT_FALSE(s::angle_from_degrees(std::numeric_limits<double>::infinity()).has_value());
}

TEST(SimConvert, ToFloatingPoint) {
    EXPECT_DOUBLE_EQ(s::to_double(Fix32::ratio(1, 4)), 0.25);
    EXPECT_FLOAT_EQ(s::to_float(Fix32::from_int(-3)), -3.0F);
    EXPECT_DOUBLE_EQ(s::to_degrees(s::Angle16::from_degrees(90)), 90.0);
    EXPECT_FLOAT_EQ(s::to_radians(s::Angle16::from_degrees(180)), 3.14159265F);
    // Round trips: every Fix32 converts to double and back unchanged.
    for (std::int32_t r = -100000; r <= 100000; r += 37) {
        ASSERT_EQ(s::fix_from_double(s::to_double(Fix32::from_raw(r)))->raw(), r);
    }
}
