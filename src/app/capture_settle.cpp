#include "app/capture_settle.hpp"

#include "engine/core/utf8_path.hpp"

#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>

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
    if (pending.empty()) return Step::capture;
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
