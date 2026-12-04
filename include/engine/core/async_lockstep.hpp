#pragma once

// Lockstep for asynchronous jobs in reproducible runs (issue #529).
//
// Worker threads finish in wall-clock time, and the main thread normally
// consumes a result on the first frame it polls it ready. The frame a result
// lands on therefore varies from run to run (a 4 s world solve lands on
// frame 2 or 3 of a run whose frames take 1.7 s), and so does everything
// that follows from it: GPU slices start a frame later, and the temporal
// histories (cloud march, TAA) carry that offset into the captured frame.
// vista's two stable outputs in CI are the two arrival frames.
//
// In a reproducible run (a fixed frame time: QUAT_FIXED_DT, and every bounded
// run, QUAT_MAX_FRAMES, which AppConfig gives 1/60 s frames: captures, CI
// screenshots, smoke tests) set_async_lockstep(true) makes every poll site
// that uses async_result_ready() consume its result on a fixed poll, blocking
// until the worker is done if it is not yet. Normal play polls without
// blocking, as before. The flag is process-wide, written once at startup.
//
// Only use it for a future whose producer never needs the main thread (a
// std::async worker that runs to completion on its own). A producer that
// only progresses between frames (the terrain streamer's external GPU jobs,
// TerrainStreamer / WorldRuntime::terrain_job_) would deadlock the main
// thread in the wait.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>

namespace engine::core {

// The poll (counting the first as 1) on which a result is consumed in
// lockstep mode: poll 1 never, poll 2 waits for the worker.
inline constexpr std::uint32_t async_lockstep_polls = 2;

namespace detail {
inline std::atomic<bool> async_lockstep_flag{false};
}

inline void set_async_lockstep(bool on) noexcept {
    detail::async_lockstep_flag.store(on, std::memory_order_relaxed);
}

[[nodiscard]] inline bool async_lockstep() noexcept {
    return detail::async_lockstep_flag.load(std::memory_order_relaxed);
}

// Whether `f`'s result may be taken on this poll. `polls` counts the polls
// of this job so far (0 when the caller starts polling it: right after
// submission, or, for the vista probe, once its GPU half has arrived); the
// call counts itself. Free-running: ready as soon as the worker is done.
// Lockstep: not before poll async_lockstep_polls, then it waits for the
// worker (a 4 s solve against 1.7 s frames waits on every run: that is the
// price of a reproducible capture).
template <typename T>
[[nodiscard]] bool async_result_ready(const std::future<T>& f, std::uint32_t& polls) {
    if (!f.valid()) return false;
    if (!async_lockstep()) {
        return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
    if (++polls < async_lockstep_polls) return false;
    f.wait();
    return true;
}

} // namespace engine::core
