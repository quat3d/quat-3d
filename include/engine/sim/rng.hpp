#pragma once

// The simulation's random number generator (ROADMAP G21.0,
// docs/design/rts.md §4.6): one PCG32 stream in the sim state, seeded from
// the match seed, drawn from at fixed points of the rules. Presentation
// randomness uses its own generators and never touches this one.
//
// PCG-XSH-RR 64/32: M. E. O'Neill, "PCG: A Family of Simple Fast
// Space-Efficient Statistically Good Algorithms for Random Number
// Generation", Harvey Mudd College HMC-CS-2014-0905 (2014); the stepping and
// seeding match the reference pcg32_srandom_r / pcg32_random_r. Bounded draws
// use D. Lemire's multiply-shift with rejection, "Fast Random Integer
// Generation in an Interval", ACM TOMACS 29(1), 2019: unbiased and integer
// only, so identical everywhere.
//
// Draw one value per statement, into a named local: two draws inside one
// expression are evaluated in an unspecified order (docs/LEARNINGS.md).

#include <cstdint>

#include "engine/sim/fixed.hpp"

namespace engine::sim {

class SimRng {
public:
    // The reference generator's default (pcg32's PCG32_INITIALIZER).
    constexpr SimRng() = default;
    // seed picks the starting point, stream one of 2^63 independent sequences.
    constexpr explicit SimRng(std::uint64_t seed, std::uint64_t stream = 0x14057b7ef767814fULL) { reseed(seed, stream); }

    constexpr void reseed(std::uint64_t seed, std::uint64_t stream) {
        state_ = 0U;
        inc_ = (stream << 1U) | 1U;
        (void)next_u32();
        state_ += seed;
        (void)next_u32();
    }

    // The raw state, for serialisation; from_state restores it exactly.
    [[nodiscard]] constexpr std::uint64_t state() const { return state_; }
    [[nodiscard]] constexpr std::uint64_t increment() const { return inc_; }
    [[nodiscard]] static constexpr SimRng from_state(std::uint64_t state, std::uint64_t increment) {
        SimRng r;
        r.state_ = state;
        r.inc_ = increment | 1U;
        return r;
    }

    [[nodiscard]] constexpr std::uint32_t next_u32() {
        const std::uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        const auto xorshifted = static_cast<std::uint32_t>(((old >> 18U) ^ old) >> 27U);
        const auto rot = static_cast<std::uint32_t>(old >> 59U);
        return (xorshifted >> rot) | (xorshifted << ((0U - rot) & 31U));
    }

    // Uniform in [0, bound); bound 0 returns 0.
    [[nodiscard]] constexpr std::uint32_t below(std::uint32_t bound) {
        if (bound == 0U) return 0U;
        std::uint64_t m = static_cast<std::uint64_t>(next_u32()) * bound;
        auto low = static_cast<std::uint32_t>(m);
        if (low < bound) {
            const std::uint32_t threshold = (0U - bound) % bound;
            while (low < threshold) {
                m = static_cast<std::uint64_t>(next_u32()) * bound;
                low = static_cast<std::uint32_t>(m);
            }
        }
        return static_cast<std::uint32_t>(m >> 32U);
    }
    // Uniform in [lo, hi] (inclusive); lo > hi returns lo.
    [[nodiscard]] constexpr std::int32_t range(std::int32_t lo, std::int32_t hi) {
        if (hi <= lo) return lo;
        const auto span = static_cast<std::uint64_t>(static_cast<std::int64_t>(hi) - lo) + 1U;
        if (span > 0xFFFFFFFFULL) return static_cast<std::int32_t>(next_u32()); // the whole int32 range
        return static_cast<std::int32_t>(static_cast<std::int64_t>(lo) + below(static_cast<std::uint32_t>(span)));
    }
    // true with probability num / den (den > 0; num >= den is always true).
    [[nodiscard]] constexpr bool chance(std::uint32_t num, std::uint32_t den) { return below(den) < num; }
    // Uniform in [0, 1) at Fix32 resolution.
    [[nodiscard]] constexpr Fix32 unit() { return Fix32::from_raw(static_cast<std::int32_t>(next_u32() >> 16U)); }

    friend constexpr bool operator==(const SimRng&, const SimRng&) = default;

private:
    std::uint64_t state_ = 0x853c49e6748fea9bULL;
    std::uint64_t inc_ = 0xda3e39cb94b95bdbULL;
};

} // namespace engine::sim
