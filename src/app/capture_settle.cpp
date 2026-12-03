#include "app/capture_settle.hpp"

#include "engine/core/utf8_path.hpp"

#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <string>

namespace quat::app {

double settle_timeout_from_env(const char* value) {
    if (value == nullptr) return k_default_settle_timeout_s;
    char*        end = nullptr;
    const double s = std::strtod(value, &end);
    if (end == value || *end != '\0' || !(s >= 0.0) || s > 3600.0) {
        std::fprintf(stderr,
                     "[app] QUAT_SETTLE_TIMEOUT_S='%s': expected seconds in [0, 3600]; "
                     "using %.0f\n",
                     value, k_default_settle_timeout_s);
        return k_default_settle_timeout_s;
    }
    return s;
}

CaptureSettle::Step CaptureSettle::step(std::span<const std::string_view> pending, double now_s) {
    if (!enabled() || timed_out_) return Step::capture;
    if (!start_s_) start_s_ = now_s;
    waited_s_ = now_s - *start_s_;
    if (pending.empty()) {
        // Work that landed within the last `converge_frames_` frames (or was
        // waited for) leaves its arrival time in the temporal history: replay
        // the settled world from a reset instead of capturing that history.
        // Once started the phase runs its full count: whether the work was
        // recent is decided at its start, not re-read as the frames go by.
        const bool recent = converged_ > 0 || held_frames_ > 0 ||
                            (last_pending_frame_ &&
                             observed_frames_ - *last_pending_frame_ <= converge_frames_);
        if (converge_frames_ > 0 && recent && converged_ < converge_frames_) {
            ++converged_;
            return Step::converge;
        }
        return Step::capture;
    }
    converged_ = 0; // new work: the settled world is gone, converge again
    pending_.clear();
    for (const std::string_view p : pending) {
        if (!pending_.empty()) pending_ += ", ";
        pending_ += p;
    }
    if (waited_s_ >= timeout_s_) {
        timed_out_ = true;
        return Step::capture;
    }
    ++held_frames_;
    return Step::hold;
}

void CaptureSettle::observe(std::span<const std::string_view> pending) {
    ++observed_frames_;
    if (!pending.empty()) last_pending_frame_ = observed_frames_;
}

std::string CaptureSettle::report() const {
    return std::format("{:.3f}\t{}\t{}\t{}", waited_s_, held_frames_, timed_out_ ? 1 : 0,
                       timed_out_ ? pending_ : std::string{});
}

void report_capture_settle(const std::filesystem::path& screenshot, const CaptureSettle& settle) {
    if (settle.timed_out()) {
        std::fprintf(stderr,
                     "[capture] settle timed out after %.1f s (%llu held frames); still pending: "
                     "%s\n",
                     settle.waited_s(), static_cast<unsigned long long>(settle.held_frames()),
                     settle.pending().c_str());
    } else {
        std::fprintf(stderr, "[capture] settled after %.2f s (%llu held frames)\n",
                     settle.waited_s(), static_cast<unsigned long long>(settle.held_frames()));
    }
    // One line per capture: did the converge phase run (#529), and why.
    if (settle.converge_frames() == 0) {
        std::fprintf(stderr, "[capture] converge: off\n");
    } else {
        const auto since = settle.frames_since_pending();
        std::fprintf(stderr,
                     "[capture] converge: ran %u of %u frames (history reset: %s; last pending "
                     "work %s frames before the shot)\n",
                     settle.converged_frames(), settle.converge_frames(),
                     settle.converged_frames() > 0 ? "yes" : "no",
                     since ? std::to_string(*since).c_str() : "never");
    }
    if (auto w = write_settle_report(screenshot, settle); !w) {
        std::fprintf(stderr, "[capture] %s\n", w.error().message.c_str());
    }
}

std::expected<void, engine::core::Error>
write_settle_report(const std::filesystem::path& screenshot, const CaptureSettle& settle) {
    std::filesystem::path path = screenshot;
    path += ".settle.tsv";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return std::unexpected(engine::core::Error{"capture settle: cannot write " +
                                                   engine::core::path_to_utf8(path)});
    }
    out << "waited_s\theld_frames\ttimed_out\tpending\n" << settle.report() << '\n';
    if (!out) {
        return std::unexpected(engine::core::Error{"capture settle: write failed: " +
                                                   engine::core::path_to_utf8(path)});
    }
    return {};
}

} // namespace quat::app
