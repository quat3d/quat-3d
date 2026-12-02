// Table sin / cos and CORDIC atan2 for Angle16 (engine/sim/angle.hpp).

#include "engine/sim/angle.hpp"

#include <array>
#include <cstdint>

namespace engine::sim {

namespace {

#include "trig_tables.inc"

constexpr std::uint32_t k_quarter = Angle16::k_units_per_turn / 4U; // 16 384 units
constexpr std::uint32_t k_frac_bits = 4U;                            // 16 units per table step

// sin(x) for x in [0, a quarter turn], x in Angle16 units: the table entry
// plus a linear step, rounded to nearest (all values are non-negative).
std::int32_t sin_quarter(std::uint32_t x) {
    const std::uint32_t i = x >> k_frac_bits;
    const std::uint32_t f = x & ((1U << k_frac_bits) - 1U);
    const std::int32_t a = k_sin_quarter[i];
    if (f == 0U) return a;
    const std::int32_t b = k_sin_quarter[i + 1U];
    const std::int32_t step = (b - a) * static_cast<std::int32_t>(f);
    return a + ((step + (1 << (k_frac_bits - 1U))) >> k_frac_bits);
}

} // namespace

Fix32 sin(Angle16 a) {
    const std::uint32_t raw = a.raw();
    const std::uint32_t quadrant = raw / k_quarter;
    const std::uint32_t x = raw % k_quarter;
    std::int32_t v = 0;
    switch (quadrant) {
    case 0U: v = sin_quarter(x); break;
    case 1U: v = sin_quarter(k_quarter - x); break;
    case 2U: v = -sin_quarter(x); break;
    default: v = -sin_quarter(k_quarter - x); break;
    }
    return Fix32::from_raw(v);
}

Fix32 cos(Angle16 a) { return sin(a + Angle16::from_raw(static_cast<std::uint16_t>(k_quarter))); }

Angle16 atan2_raw(std::int64_t y, std::int64_t x) {
    const std::uint64_t ux = detail::magnitude(x);
    const std::uint64_t uy = detail::magnitude(y);
    const std::uint64_t m = ux > uy ? ux : uy;
    if (m == 0U) return Angle16{};

    // Scale so the larger magnitude is in [2^40, 2^41): enough bits for a
    // 2^-32-turn result, and room for the CORDIC gain (about 1.65) in int64.
    constexpr std::uint64_t k_low = std::uint64_t{1} << 40U;
    std::uint64_t sx = ux;
    std::uint64_t sy = uy;
    std::uint64_t mm = m;
    while (mm >= (k_low << 1U)) {
        mm >>= 1U;
        sx >>= 1U;
        sy >>= 1U;
    }
    while (mm < k_low) {
        mm <<= 1U;
        sx <<= 1U;
        sy <<= 1U;
    }
    // Turn the left half-plane into the right one by a half turn, (x, y) ->
    // (-x, -y): the CORDIC converges for angles within about ±99.9°. vx is
    // then |x| either way.
    auto vx = static_cast<std::int64_t>(sx);
    auto vy = static_cast<std::int64_t>(sy);
    if ((y < 0) != (x < 0)) vy = -vy;
    std::uint32_t angle = x < 0 ? 0x80000000U : 0U; // 2^32 units per turn
    // Vectoring mode: rotate (vx, vy) onto the +x axis by ±atan(2^-i),
    // summing the rotations. Arithmetic shifts of negative values are
    // defined (C++20) and round toward negative infinity identically on
    // every platform.
    for (std::uint32_t i = 0; i < k_cordic_atan.size(); ++i) {
        const std::int64_t dx = vy >> i;
        const std::int64_t dy = vx >> i;
        if (vy > 0) {
            vx += dx;
            vy -= dy;
            angle += k_cordic_atan[i];
        } else if (vy < 0) {
            vx -= dx;
            vy += dy;
            angle -= k_cordic_atan[i];
        } else {
            break;
        }
    }
    // Round 2^32 units per turn to 2^16, to nearest (ties up), wrapping.
    return Angle16::from_raw(static_cast<std::uint16_t>((angle + 0x8000U) >> 16U));
}

FixVec2 rotate(FixVec2 v, Angle16 a) {
    const std::int64_t c = cos(a).raw();
    const std::int64_t s = sin(a).raw();
    const std::int64_t x = static_cast<std::int64_t>(v.x.raw()) * c - static_cast<std::int64_t>(v.y.raw()) * s;
    const std::int64_t y = static_cast<std::int64_t>(v.x.raw()) * s + static_cast<std::int64_t>(v.y.raw()) * c;
    const auto round_q16 = [](std::int64_t p) {
        const std::uint64_t m = (detail::magnitude(p) + 0x8000U) >> 16U;
        return Fix32::from_raw(detail::narrow_wrap(p < 0 ? -static_cast<std::int64_t>(m) : static_cast<std::int64_t>(m)));
    };
    return {round_q16(x), round_q16(y)};
}

} // namespace engine::sim
