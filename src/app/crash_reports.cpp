// Crash reports for the editor and the player — see crash_reports.hpp.

#include "app/crash_reports.hpp"

#include <filesystem>
#include <optional>
#include <string>

#include "app/asset_root.hpp"
#include "engine/core/crash_report.hpp"
#include "engine/core/env.hpp"
#include "engine/core/log.hpp"
#include "engine/core/utf8_path.hpp"

namespace quat::app {

void install_crash_reports() {
    namespace core = engine::core;
    if (core::env_flag("QUAT_NO_CRASH_HANDLER")) return;
    core::CrashReportConfig config;
    const std::optional<std::filesystem::path> dir = core::env_path("QUAT_CRASH_DIR");
    config.directory = dir && !dir->empty() ? *dir : project_root() / "logs" / "crashes";
    config.build_id = core::default_build_id();
    if (auto ok = core::install_crash_handler(config); !ok) {
        core::log_message(core::LogLevel::warn, "crash", ok.error().message + " (no crash reports)");
        return;
    }
    core::log_message(core::LogLevel::info, "crash",
                      "crash reports go to " + core::path_to_utf8(core::crash_report_directory()));
}

} // namespace quat::app
