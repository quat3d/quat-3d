#pragma once

// Crash reports (ROADMAP A14.2, issue #329): when the engine dies of a fatal
// signal (POSIX: SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP) or an
// unhandled structured exception (Windows), a handler writes a plain-text
// report into the report directory before the process ends. A model reads it
// afterwards through quat-mcp's `debug_last_crash`, which needs no running
// engine. The format is documented in docs/remote-control.md ("Crash
// reports").
//
// The POSIX handler runs on an alternate signal stack (so a stack overflow on
// the main thread still reports) and uses only async-signal-safe calls,
// except backtrace_symbols_fd's symbol lookup (what every Unix crash reporter
// does). The Windows filter walks the faulting thread's stack with dbghelp.
//
// The report ends with the last log lines: log_ring() feeds a fixed, lock-free
// tail that the handler reads without taking the ring's mutex.

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

#include "engine/core/error.hpp"

namespace engine::core {

struct CrashReportConfig {
    // Where reports go (created if missing). Files are named
    // crash-<unix seconds>-<pid>.txt; installing keeps the newest `keep`.
    std::filesystem::path directory;
    // Free text identifying the build ("quat3d 0.9.0 clang 19 release").
    std::string build_id;
    std::size_t keep = 10;
};

// Installs the handlers process-wide (again: replaces the configuration).
// Fails when the directory cannot be created or the handlers cannot be set.
[[nodiscard]] std::expected<void, Error> install_crash_handler(const CrashReportConfig& config);

// Whether a handler is installed.
[[nodiscard]] bool crash_handler_installed();

// The directory reports are written to (empty when not installed).
[[nodiscard]] std::filesystem::path crash_report_directory();

// The default build id: engine version, compiler and configuration.
[[nodiscard]] std::string default_build_id();

// Appends one line to the crash tail (log_ring() calls it for every line).
// Lock-free and allocation-free; long lines are cut.
void crash_tail_note(std::string_view category, std::string_view level, std::string_view message);

namespace detail {
// The newest `max_lines` tail lines, oldest first, joined with '\n' — what a
// report would carry now (tests).
[[nodiscard]] std::string crash_tail_text(std::size_t max_lines);
} // namespace detail

} // namespace engine::core
