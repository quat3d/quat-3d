#pragma once

// The fixed-tick accumulator that drives a SimWorld from frame time
// (ROADMAP G21.0, docs/design/rts.md §4.1), after Fiedler's "Fix Your
// Timestep!" (2004): real time accumulates, whole ticks are run, and the
// remainder becomes `alpha`, the fraction of a tick presentation
// interpolates by between the previous and current states.
//
// Everything is integer (microseconds × tick rate), so the scheduler itself
// is deterministic too, but it only decides *when* ticks run: their results
// never depend on it. Game speed scales the accumulated time, never the tick
// length, so a game runs the same ticks at any speed. At most
// k_max_ticks_per_advance run per call; a longer hitch slows the game rather
// than spiralling (the surplus is dropped).

#include <cstdint>

#include "engine/sim/fixed.hpp"

namespace engine::sim {

class TickScheduler {
public:
    static constexpr std::uint32_t k_max_ticks_per_advance = 4;

    explicit TickScheduler(std::uint32_t tick_hz = 20);

    // Adds `real_us` microseconds of frame time (negative counts as 0) and
    // returns how many ticks to run now (0 when paused).
    [[nodiscard]] std::uint32_t advance(std::int64_t real_us);

    // Fraction of the next tick already accumulated, in [0, 1).
    [[nodiscard]] Fix32 alpha() const;

    // Speed factor, 1/16 .. 16 (clamped); 1 is real time.
    void set_speed(Fix32 speed);
    [[nodiscard]] Fix32 speed() const { return speed_; }
    void set_paused(bool paused) { paused_ = paused; }
    [[nodiscard]] bool paused() const { return paused_; }
    void set_tick_hz(std::uint32_t tick_hz);
    [[nodiscard]] std::uint32_t tick_hz() const { return tick_hz_; }
    // Forget the accumulated time (after a load or a step from a tool).
    void reset() { acc_ = 0; }

private:
    static constexpr std::int64_t k_us_per_second = 1000000;

    std::uint32_t tick_hz_ = 20;
    Fix32 speed_ = Fix32::one();
    bool paused_ = false;
    // Accumulated time in microseconds × tick_hz: a tick is due per
    // k_us_per_second of it.
    std::int64_t acc_ = 0;
};

} // namespace engine::sim
