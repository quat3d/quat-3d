#pragma once

// Fixed-point numbers for the deterministic simulation (ROADMAP G21.0,
// docs/design/rts.md §4.3, decision D2).
//
// The simulation's state never holds a float: positions, velocities, radii
// and every product of them are integers, so the same inputs give the same
// bits on every compiler, OS and (later, G21.2c) GPU. Floats are not
// reproducible across GPU vendors and only with care across CPU compilers;
// fixed point is the standard lockstep answer (Fiedler, "Floating Point
// Determinism", 2010; Bettner & Terrano, "1500 Archers on a 28.8", GDC 2001).
//
// Fix32 is Q16.16 in an int32: ±32 768 at a resolution of 1/65 536 (15 µm
// for metres). Products and sums of products use int64. Every operation's
// rounding is specified here and implemented without relying on anything a
// platform may choose:
//   - add / sub / neg wrap modulo 2^32 (computed in uint32, never signed
//     overflow); debug builds assert that they do not wrap.
//   - mul rounds to nearest, ties away from zero (on the magnitude, then the
//     sign is applied); results outside the range wrap and assert in debug.
//   - div divides magnitudes as unsigned integers and applies the sign:
//     rounds toward zero, never uses signed division of negative operands.
//     Division by zero saturates to ±max (asserting in debug).
//   - sqrt rounds to nearest; negative input gives 0 (asserting in debug).
// Conversions from and to floating point (load time, presentation) live in
// engine/sim/convert.hpp, the only sim header allowed to name a float type.

#include <cassert>
#include <compare>
#include <cstdint>
#include <limits>

namespace engine::sim {

// floor(sqrt(n)), exact for every n (bit-by-bit; no floating point).
[[nodiscard]] std::uint32_t isqrt_floor(std::uint64_t n);
// sqrt(n) rounded to nearest (ties cannot occur for integers).
[[nodiscard]] std::uint32_t isqrt_round(std::uint64_t n);

namespace detail {

// A signed 64-bit value narrowed to int32 modulo 2^32 (C++20 defines the
// conversion); debug builds assert it was in range.
[[nodiscard]] constexpr std::int32_t narrow_wrap(std::int64_t v) {
    assert(v >= std::numeric_limits<std::int32_t>::min() && v <= std::numeric_limits<std::int32_t>::max() &&
           "Fix32 overflow");
    return static_cast<std::int32_t>(v);
}

[[nodiscard]] constexpr std::uint64_t magnitude(std::int64_t v) {
    // -v of INT64_MIN would overflow; 0 - uint64(v) is its two's-complement
    // magnitude for every value.
    return v < 0 ? 0U - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
}

// Q16.16 * Q16.16 -> Q16.16, rounding to nearest with ties away from zero.
[[nodiscard]] constexpr std::int64_t mul_q16(std::int64_t a, std::int64_t b) {
    const std::int64_t p = a * b;
    const std::uint64_t m = (magnitude(p) + 0x8000U) >> 16U;
    return p < 0 ? -static_cast<std::int64_t>(m) : static_cast<std::int64_t>(m);
}

// num / den as Q16.16 quotient of two values that share a scale, computed on
// magnitudes (round toward zero); den == 0 saturates by the sign of num.
[[nodiscard]] constexpr std::int32_t div_q16(std::int64_t num, std::int64_t den) {
    const bool negative = (num < 0) != (den < 0);
    if (den == 0) {
        assert(false && "Fix32 division by zero");
        return num < 0 ? std::numeric_limits<std::int32_t>::min() : std::numeric_limits<std::int32_t>::max();
    }
    const std::uint64_t n = magnitude(num);
    const std::uint64_t d = magnitude(den);
    // n << 16 must not lose bits: callers pass |num| < 2^47.
    assert(n < (std::uint64_t{1} << 47U) && "Fix32 division operand out of range");
    const std::uint64_t q = (n << 16U) / d;
    const std::int64_t s = negative ? -static_cast<std::int64_t>(q) : static_cast<std::int64_t>(q);
    return narrow_wrap(s);
}

} // namespace detail

class Fix32 {
public:
    static constexpr int k_frac_bits = 16;
    static constexpr std::int32_t k_one_raw = 1 << k_frac_bits;

    constexpr Fix32() = default;

    [[nodiscard]] static constexpr Fix32 from_raw(std::int32_t raw) {
        Fix32 f;
        f.raw_ = raw;
        return f;
    }
    // An integer, asserting in debug builds that it fits (±32 767).
    [[nodiscard]] static constexpr Fix32 from_int(std::int32_t v) {
        return from_raw(detail::narrow_wrap(static_cast<std::int64_t>(v) * k_one_raw));
    }
    // num / den, rounded toward zero, for constants written without floats:
    // Fix32::ratio(42, 10) is 4.2. den must not be 0.
    [[nodiscard]] static constexpr Fix32 ratio(std::int64_t num, std::int64_t den) {
        return from_raw(detail::div_q16(num, den));
    }

    [[nodiscard]] static constexpr Fix32 zero() { return from_raw(0); }
    [[nodiscard]] static constexpr Fix32 one() { return from_raw(k_one_raw); }
    [[nodiscard]] static constexpr Fix32 max() { return from_raw(std::numeric_limits<std::int32_t>::max()); }
    [[nodiscard]] static constexpr Fix32 min() { return from_raw(std::numeric_limits<std::int32_t>::min()); }
    [[nodiscard]] static constexpr Fix32 epsilon() { return from_raw(1); }

    [[nodiscard]] constexpr std::int32_t raw() const { return raw_; }
    // The integer part, rounded toward negative infinity.
    [[nodiscard]] constexpr std::int32_t floor_int() const { return raw_ >> k_frac_bits; }
    // Rounded to the nearest integer, ties toward positive infinity.
    [[nodiscard]] constexpr std::int32_t round_int() const {
        return static_cast<std::int32_t>((static_cast<std::int64_t>(raw_) + (k_one_raw / 2)) >> k_frac_bits);
    }

    friend constexpr auto operator<=>(Fix32, Fix32) = default;
    friend constexpr bool operator==(Fix32, Fix32) = default;

    [[nodiscard]] friend constexpr Fix32 operator+(Fix32 a, Fix32 b) {
        assert(!add_overflows(a.raw_, b.raw_) && "Fix32 overflow");
        return from_raw(static_cast<std::int32_t>(static_cast<std::uint32_t>(a.raw_) + static_cast<std::uint32_t>(b.raw_)));
    }
    [[nodiscard]] friend constexpr Fix32 operator-(Fix32 a, Fix32 b) {
        assert(!sub_overflows(a.raw_, b.raw_) && "Fix32 overflow");
        return from_raw(static_cast<std::int32_t>(static_cast<std::uint32_t>(a.raw_) - static_cast<std::uint32_t>(b.raw_)));
    }
    [[nodiscard]] friend constexpr Fix32 operator-(Fix32 a) { return Fix32{} - a; }
    [[nodiscard]] friend constexpr Fix32 operator*(Fix32 a, Fix32 b) {
        return from_raw(detail::narrow_wrap(detail::mul_q16(a.raw_, b.raw_)));
    }
    [[nodiscard]] friend constexpr Fix32 operator/(Fix32 a, Fix32 b) {
        return from_raw(detail::div_q16(a.raw_, b.raw_));
    }
    // Scaling by a plain integer is exact (no rounding).
    [[nodiscard]] friend constexpr Fix32 operator*(Fix32 a, std::int32_t k) {
        return from_raw(detail::narrow_wrap(static_cast<std::int64_t>(a.raw_) * k));
    }
    [[nodiscard]] friend constexpr Fix32 operator*(std::int32_t k, Fix32 a) { return a * k; }

    constexpr Fix32& operator+=(Fix32 o) { return *this = *this + o; }
    constexpr Fix32& operator-=(Fix32 o) { return *this = *this - o; }
    constexpr Fix32& operator*=(Fix32 o) { return *this = *this * o; }
    constexpr Fix32& operator/=(Fix32 o) { return *this = *this / o; }

private:
    [[nodiscard]] static constexpr bool add_overflows(std::int32_t a, std::int32_t b) {
        const std::int64_t s = static_cast<std::int64_t>(a) + b;
        return s < std::numeric_limits<std::int32_t>::min() || s > std::numeric_limits<std::int32_t>::max();
    }
    [[nodiscard]] static constexpr bool sub_overflows(std::int32_t a, std::int32_t b) {
        const std::int64_t s = static_cast<std::int64_t>(a) - b;
        return s < std::numeric_limits<std::int32_t>::min() || s > std::numeric_limits<std::int32_t>::max();
    }

    std::int32_t raw_ = 0;
};


[[nodiscard]] constexpr Fix32 abs(Fix32 v) { return v.raw() < 0 ? -v : v; }
[[nodiscard]] constexpr Fix32 min(Fix32 a, Fix32 b) { return b < a ? b : a; }
[[nodiscard]] constexpr Fix32 max(Fix32 a, Fix32 b) { return a < b ? b : a; }
[[nodiscard]] constexpr Fix32 clamp(Fix32 v, Fix32 lo, Fix32 hi) { return min(max(v, lo), hi); }
// sqrt rounded to nearest; negative input gives 0 (asserting in debug).
[[nodiscard]] Fix32 sqrt(Fix32 v);

// A 2D vector of Fix32 (the simulation is 2D on the ground plane: x and y
// are world X and Z, see engine/scene/sim_session.hpp). Dot, cross and
// squared length return exact Q32.32 int64 values; they assume components
// below 16 384 in magnitude (2^30 raw; four times a 4 km map's extent), so
// a sum of two products fits int64. Debug builds check it.
struct FixVec2 {
    Fix32 x;
    Fix32 y;

    friend constexpr bool operator==(FixVec2, FixVec2) = default;

    [[nodiscard]] friend constexpr FixVec2 operator+(FixVec2 a, FixVec2 b) { return {a.x + b.x, a.y + b.y}; }
    [[nodiscard]] friend constexpr FixVec2 operator-(FixVec2 a, FixVec2 b) { return {a.x - b.x, a.y - b.y}; }
    [[nodiscard]] friend constexpr FixVec2 operator-(FixVec2 a) { return {-a.x, -a.y}; }
    [[nodiscard]] friend constexpr FixVec2 operator*(FixVec2 a, Fix32 s) { return {a.x * s, a.y * s}; }
    [[nodiscard]] friend constexpr FixVec2 operator*(Fix32 s, FixVec2 a) { return a * s; }
    [[nodiscard]] friend constexpr FixVec2 operator*(FixVec2 a, std::int32_t k) { return {a.x * k, a.y * k}; }
    [[nodiscard]] friend constexpr FixVec2 operator/(FixVec2 a, Fix32 s) { return {a.x / s, a.y / s}; }
    constexpr FixVec2& operator+=(FixVec2 o) { return *this = *this + o; }
    constexpr FixVec2& operator-=(FixVec2 o) { return *this = *this - o; }
};

namespace detail {
[[nodiscard]] constexpr bool vec_in_product_range(FixVec2 v) {
    constexpr std::int32_t k_limit = std::int32_t{1} << 30; // 16 384.0 in Q16.16
    return v.x.raw() > -k_limit && v.x.raw() < k_limit && v.y.raw() > -k_limit && v.y.raw() < k_limit;
}
} // namespace detail

// a · b in Q32.32 (exact).
[[nodiscard]] constexpr std::int64_t dot_q32(FixVec2 a, FixVec2 b) {
    assert(detail::vec_in_product_range(a) && detail::vec_in_product_range(b) && "FixVec2 product out of range");
    return static_cast<std::int64_t>(a.x.raw()) * b.x.raw() + static_cast<std::int64_t>(a.y.raw()) * b.y.raw();
}
// a × b (the z of the 3D cross product) in Q32.32 (exact).
[[nodiscard]] constexpr std::int64_t cross_q32(FixVec2 a, FixVec2 b) {
    assert(detail::vec_in_product_range(a) && detail::vec_in_product_range(b) && "FixVec2 product out of range");
    return static_cast<std::int64_t>(a.x.raw()) * b.y.raw() - static_cast<std::int64_t>(a.y.raw()) * b.x.raw();
}
// |v|² in Q32.32 (exact): compare distances with it, no square root needed.
[[nodiscard]] constexpr std::uint64_t length_sq_q32(FixVec2 v) {
    assert(detail::vec_in_product_range(v) && "FixVec2 product out of range");
    const std::uint64_t x = detail::magnitude(v.x.raw());
    const std::uint64_t y = detail::magnitude(v.y.raw());
    return x * x + y * y;
}
// a · b rounded to Fix32 (nearest, ties away from zero).
[[nodiscard]] constexpr Fix32 dot(FixVec2 a, FixVec2 b) {
    const std::int64_t p = dot_q32(a, b);
    const std::uint64_t m = (detail::magnitude(p) + 0x8000U) >> 16U;
    return Fix32::from_raw(detail::narrow_wrap(p < 0 ? -static_cast<std::int64_t>(m) : static_cast<std::int64_t>(m)));
}
// |v| rounded to nearest: sqrt of a Q32.32 value is Q16.16.
[[nodiscard]] Fix32 length(FixVec2 v);
// v scaled to unit length (rounded per component); the zero vector stays zero.
[[nodiscard]] FixVec2 normalized(FixVec2 v);

} // namespace engine::sim
