// Floating-point conversions for load time and presentation
// (engine/sim/convert.hpp). The only simulation source allowed to use float
// and double (tests/sim/sim_rules_test.cpp).

#include "engine/sim/convert.hpp"

#include <cmath>
#include <cstdint>

namespace engine::sim {

namespace {

// v rounded half to even, computed explicitly so the current floating-point
// rounding mode cannot change it. v must be finite.
double round_half_even(double v) {
    const double lower = std::floor(v);
    const double diff = v - lower; // exact: v and lower are within 1 of each other
    if (diff < 0.5) return lower;
    if (diff > 0.5) return lower + 1.0;
    return std::fmod(lower, 2.0) == 0.0 ? lower : lower + 1.0;
}

} // namespace

std::optional<Fix32> fix_from_double(double v) {
    if (!std::isfinite(v)) return std::nullopt;
    // Scaling by a power of two is exact (no Fix32-range value is subnormal
    // or overflows once scaled).
    const double scaled = round_half_even(v * static_cast<double>(Fix32::k_one_raw));
    if (scaled < -2147483648.0 || scaled > 2147483647.0) return std::nullopt;
    return Fix32::from_raw(static_cast<std::int32_t>(scaled));
}

std::optional<Angle16> angle_from_degrees(double degrees) {
    if (!std::isfinite(degrees)) return std::nullopt;
    constexpr double k_units = static_cast<double>(Angle16::k_units_per_turn);
    double units = std::fmod(degrees / 360.0 * k_units, k_units); // in (-65536, 65536)
    if (units < 0.0) units += k_units;
    units = round_half_even(units);
    const auto whole = static_cast<std::uint32_t>(units); // 0 .. 65536
    return Angle16::from_raw(static_cast<std::uint16_t>(whole & 0xFFFFU));
}

double to_double(Fix32 v) { return static_cast<double>(v.raw()) / static_cast<double>(Fix32::k_one_raw); }

float to_float(Fix32 v) { return static_cast<float>(to_double(v)); }

double to_degrees(Angle16 a) { return static_cast<double>(a.raw()) * 360.0 / static_cast<double>(Angle16::k_units_per_turn); }

float to_radians(Angle16 a) {
    constexpr double k_two_pi = 6.283185307179586476925;
    return static_cast<float>(static_cast<double>(a.raw()) * k_two_pi / static_cast<double>(Angle16::k_units_per_turn));
}

} // namespace engine::sim
