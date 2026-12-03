#pragma once

// Capture settling (#408 / #409 / #215): a bounded capture run
// (QUAT_MAX_FRAMES + QUAT_SCREENSHOT) counts frames, but terrain tiles,
// the vista, texture sets and particle flipbooks load asynchronously in
// wall-clock time. On a fast GPU the last frame came before they landed
// (the NVIDIA L4 rendered the vista scene in 2 s and captured its
// placeholder); on lavapipe a frame takes seconds, so they always won.
//
// Before the captured frame, the application asks CaptureSettle whether to
// capture or hold. While it holds, the frame renders with simulation and
// render time frozen (only terrain transitions advance), so the captured
// frame shows the same world however long the wait was. The render-frame
// index still advances, so TAA jitter, dither / alpha-hash seeds and the
// temporal GI and cloud sequences keep converging on the static view as in
// an unheld run (a frozen index converged the history onto one jitter
// sample, #419 review). A
// wall-clock limit (QUAT_SETTLE_TIMEOUT_S, default 120 s; 0 disables
// settling) captures anyway and marks the capture: the run writes
// `<screenshot>.settle.tsv` with the wait, held frames, whether it timed out
// and what was still pending, for scripts/ci-screenshots.sh.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <future>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "engine/core/error.hpp"

namespace quat::app {

inline constexpr double k_default_settle_timeout_s = 120.0;

// QUAT_SETTLE_TIMEOUT_S: seconds in [0, 3600] (0 disables settling); null or
// malformed (reported on stderr) gives the default.
[[nodiscard]] double settle_timeout_from_env(const char* value);

class CaptureSettle {
public:
    enum class Step : std::uint8_t { capture, hold };

    explicit CaptureSettle(double timeout_s = k_default_settle_timeout_s)
        : timeout_s_(timeout_s) {}

    [[nodiscard]] bool enabled() const { return timeout_s_ > 0.0; }

    // Called before each frame that would be the captured one, with the
    // asynchronous work still pending and the wall clock (seconds, any
    // epoch): hold while work is pending and the limit is not reached.
    [[nodiscard]] Step step(std::span<const std::string_view> pending, double now_s);

    [[nodiscard]] double        waited_s() const { return waited_s_; }
    [[nodiscard]] std::uint64_t held_frames() const { return held_frames_; }
    [[nodiscard]] bool          timed_out() const { return timed_out_; }
    // What was pending at the last hold or at the timeout ("" when none).
    [[nodiscard]] const std::string& pending() const { return pending_; }

    // One TSV line: waited_s, held_frames, timed_out (0/1), pending.
    [[nodiscard]] std::string report() const;

private:
    double                timeout_s_;
    std::optional<double> start_s_;
    double                waited_s_ = 0.0;
    std::uint64_t         held_frames_ = 0;
    bool                  timed_out_ = false;
    std::string           pending_;
};

// An asynchronous job is pending until the main thread has consumed its
// result (get()), not only until it is ready: a finished tile is applied
// later in the frame (after the scene is gathered), so the frame it arrives
// on would still show the world without it.
template <typename T> [[nodiscard]] bool pending_until_consumed(const std::future<T>& job) {
    return job.valid();
}

// The dt a frame advances the simulation by. A capture (fixed_dt set) never
// reads the measured frame time, so physics, animation and every other system
// see the same dt however a runner's real frames jitter (#529); a held frame
// (the captured frame is still ahead) advances nothing. Normal play (no
// fixed_dt) uses the measured time unchanged.
[[nodiscard]] inline float capture_frame_dt(std::optional<float> fixed_dt, float measured_dt,
                                            bool held) {
    if (held) return 0.0F;
    return fixed_dt.value_or(measured_dt);
}

// Logs the settle on stderr ("[capture] settled after ..." or "[capture]
// settle timed out after ...; still pending: ...") and writes the report
// next to the screenshot (errors are logged, not fatal: the image stands).
void report_capture_settle(const std::filesystem::path& screenshot, const CaptureSettle& settle);

// Writes report() with a header line to `<screenshot>.settle.tsv`.
[[nodiscard]] std::expected<void, engine::core::Error>
write_settle_report(const std::filesystem::path& screenshot, const CaptureSettle& settle);

} // namespace quat::app
