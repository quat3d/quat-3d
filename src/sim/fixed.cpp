// Fixed-point helpers that are not constexpr one-liners (engine/sim/fixed.hpp).

#include "engine/sim/fixed.hpp"

namespace engine::sim {

std::uint32_t isqrt_floor(std::uint64_t n) {
    // Digit-by-digit (base 4) square root: the result is exact, needs no
    // division and no floating point, and costs at most 32 iterations.
    std::uint64_t result = 0U;
    std::uint64_t bit = std::uint64_t{1} << 62U;
    while (bit > n) bit >>= 2U;
    while (bit != 0U) {
        if (n >= result + bit) {
            n -= result + bit;
            result = (result >> 1U) + bit;
        } else {
            result >>= 1U;
        }
        bit >>= 2U;
    }
    return static_cast<std::uint32_t>(result);
}

std::uint32_t isqrt_round(std::uint64_t n) {
    const std::uint32_t s = isqrt_floor(n);
    // sqrt(n) rounds up when n > (s + 1/2)^2 = s^2 + s + 1/4, i.e. when
    // n - s^2 > s for integers. The one result past uint32 saturates.
    const std::uint64_t rest = n - static_cast<std::uint64_t>(s) * s;
    if (rest > s && s != 0xFFFFFFFFU) return s + 1U;
    return s;
}

Fix32 sqrt(Fix32 v) {
    assert(v.raw() >= 0 && "sqrt of a negative Fix32");
    if (v.raw() <= 0) return Fix32::zero();
    // sqrt(r / 2^16) * 2^16 = sqrt(r * 2^16).
    return Fix32::from_raw(static_cast<std::int32_t>(isqrt_round(static_cast<std::uint64_t>(v.raw()) << 16U)));
}

Fix32 length(FixVec2 v) {
    // sqrt of a Q32.32 value is Q16.16; |v| < 2^30.5 raw, inside int32.
    return Fix32::from_raw(static_cast<std::int32_t>(isqrt_round(length_sq_q32(v))));
}

FixVec2 normalized(FixVec2 v) {
    const Fix32 len = length(v);
    if (len == Fix32::zero()) return {};
    return {v.x / len, v.y / len};
}

} // namespace engine::sim
