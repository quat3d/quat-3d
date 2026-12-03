// Fixed-tick accumulator (engine/sim/tick_scheduler.hpp).

#include "engine/sim/tick_scheduler.hpp"

#include <algorithm>

namespace engine::sim {

TickScheduler::TickScheduler(std::uint32_t tick_hz) { set_tick_hz(tick_hz); }

void TickScheduler::set_tick_hz(std::uint32_t tick_hz) {
    tick_hz_ = std::clamp<std::uint32_t>(tick_hz, 1U, 1000U);
    acc_ = 0;
}

void TickScheduler::set_speed(Fix32 speed) { speed_ = clamp(speed, Fix32::ratio(1, 16), Fix32::from_int(16)); }

std::uint32_t TickScheduler::advance(std::int64_t real_us) {
    if (paused_) return 0;
    // A frame longer than a second is a hitch; cap it before scaling so the
    // products below stay far inside int64.
    const std::int64_t us = std::clamp<std::int64_t>(real_us, 0, k_us_per_second);
    // us * speed (Q16.16), rounded to nearest: at most 16 s.
    const std::int64_t scaled = (us * speed_.raw() + (std::int64_t{1} << 15)) >> 16;
    acc_ += scaled * tick_hz_;
    const std::int64_t due = acc_ / k_us_per_second;
    const auto run = static_cast<std::uint32_t>(std::min<std::int64_t>(due, k_max_ticks_per_advance));
    acc_ -= static_cast<std::int64_t>(run) * k_us_per_second;
    if (due > k_max_ticks_per_advance) acc_ %= k_us_per_second; // drop the surplus, keep the phase
    return run;
}

Fix32 TickScheduler::alpha() const {
    return Fix32::from_raw(static_cast<std::int32_t>((acc_ << 16) / k_us_per_second));
}

} // namespace engine::sim
