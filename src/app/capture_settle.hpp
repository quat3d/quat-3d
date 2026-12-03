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

// Frames a settled capture renders, frozen and with its history reset, before
// the captured one (#529). Held frames run in wall-clock time, so the history
// the shot inherits (TAA, sky / cloud / fog / GI accumulation) and its jitter
// and sampling phase depended on how long the wait was, and on the frame an
// asynchronous job happened to land. Restarting the history from the settled
// world and counting a fixed number of frames makes the shot a function of the
// world alone.
inline constexpr std::uint32_t k_capture_converge_frames = 32;

// QUAT_SETTLE_TIMEOUT_S: seconds in [0, 3600] (0 disables settling); null or
// malformed (reported on stderr) gives the default.
[[nodiscard]] double settle_timeout_from_env(const char* value);

class CaptureSettle {
public:
    // hold: asynchronous work is pending. converge: nothing is pending but
    // the work landed in wall-clock time close to (or after) this capture, so
    // the frame is a fixed-count, history-reset frame ahead of the shot.
    enum class Step : std::uint8_t { capture, hold, converge };

    // `converge_frames` 0 turns the converge phase off (hold, then capture).
    explicit CaptureSettle(double timeout_s = k_default_settle_timeout_s,
                           std::uint32_t converge_frames = 0)
        : timeout_s_(timeout_s), converge_frames_(converge_frames) {}

    [[nodiscard]] bool enabled() const { return timeout_s_ > 0.0; }

    // Called before each frame that would be the captured one, with the
    // asynchronous work still pending and the wall clock (seconds, any
    // epoch): hold while work is pending and the limit is not reached.
    [[nodiscard]] Step step(std::span<const std::string_view> pending, double now_s);

    // Once per rendered frame of a bounded run, with the pending work then:
    // remembers the last frame that had any, so step() knows whether this
    // run's history can still depend on when that work landed.
    void observe(std::span<const std::string_view> pending);

    // Converge frames returned since the last hold (0 before the first).
    [[nodiscard]] std::uint32_t converged_frames() const { return converged_; }
    // True right after step() returned the first converge frame: the caller
    // restarts the temporal history for it.
    [[nodiscard]] bool restarts_history() const { return converged_ == 1; }
    // The configured converge length (0: converge is off for this run), and how
    // many observed frames ago work was last pending (nullopt: never).
    [[nodiscard]] std::uint32_t converge_frames() const { return converge_frames_; }
    [[nodiscard]] std::optional<std::uint64_t> frames_since_pending() const {
        if (!last_pending_frame_) return std::nullopt;
        return observed_frames_ - *last_pending_frame_;
    }

    [[nodiscard]] double        waited_s() const { return waited_s_; }
    [[nodiscard]] std::uint64_t held_frames() const { return held_frames_; }
    [[nodiscard]] bool          timed_out() const { return timed_out_; }
    // What was pending at the last hold or at the timeout ("" when none).
    [[nodiscard]] const std::string& pending() const { return pending_; }

    // One TSV line: waited_s, held_frames, timed_out (0/1), pending.
    [[nodiscard]] std::string report() const;

private:
    double                timeout_s_;
    std::uint32_t         converge_frames_;
    std::uint32_t         converged_ = 0;
    std::uint64_t         observed_frames_ = 0;
    std::optional<std::uint64_t> last_pending_frame_;
    std::optional<double> start_s_;
    double                waited_s_ = 0.0;
    std::uint64_t         held_frames_ = 0;
    bool                  timed_out_ = false;
    std::string           pending_;
};

// The simulated seconds a frame advances: nothing while frozen (held or
// converging), else the run's fixed dt, else the measured frame time. A run
// with a fixed dt never sees the wall clock here, however long a frame took.
[[nodiscard]] inline float capture_frame_dt(std::optional<float> fixed_dt, float measured_dt,
                                            bool frozen) {
    if (frozen) return 0.0F;
    return fixed_dt.value_or(measured_dt);
}

// The render-frame index of a frame (TAA jitter, sampling seeds, temporal
// sequences). Before any converge phase it is the count of rendered frames;
// from the first converge frame on it counts the presented frames plus the
// converge frames so far, which a wall-clock-length wait cannot change.
// `converged` is CaptureSettle::converged_frames() and `converging` whether
// this frame is itself a converge frame.
[[nodiscard]] inline std::uint64_t capture_render_index(std::uint32_t converged, bool converging,
                                                        std::uint64_t presented,
                                                        std::uint64_t rendered) {
    if (converged == 0) return rendered;
    return presented + converged - (converging ? 1U : 0U);
}

// An asynchronous job is pending until the main thread has consumed its
// result (get()), not only until it is ready: a finished tile is applied
// later in the frame (after the scene is gathered), so the frame it arrives
// on would still show the world without it.
template <typename T> [[nodiscard]] bool pending_until_consumed(const std::future<T>& job) {
    return job.valid();
}

// Logs the settle on stderr ("[capture] settled after ..." or "[capture]
// settle timed out after ...; still pending: ...") and writes the report
// next to the screenshot (errors are logged, not fatal: the image stands).
void report_capture_settle(const std::filesystem::path& screenshot, const CaptureSettle& settle);

// Writes report() with a header line to `<screenshot>.settle.tsv`.
[[nodiscard]] std::expected<void, engine::core::Error>
write_settle_report(const std::filesystem::path& screenshot, const CaptureSettle& settle);

} // namespace quat::app
