#pragma once

// Shared by crash_report.cpp and the platform handlers
// (crash_report_posix.cpp, crash_report_windows.cpp). Everything here that a
// handler calls is async-signal-safe: fixed buffers, no allocation, no locks.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>

#include "engine/core/error.hpp"

namespace engine::core::crash_detail {

using PathChar = std::filesystem::path::value_type;

// Writes `size` bytes of `data` to the report being written.
using Emit = void (*)(void* sink, const char* data, std::size_t size);

// The installed configuration, in fixed buffers the handler reads.
constexpr std::size_t k_max_path = 1024;
[[nodiscard]] const PathChar* directory(); // NUL-terminated, no trailing separator
[[nodiscard]] const char*     build_id();  // NUL-terminated

// Formats into the end of [.., end); returns the first character.
[[nodiscard]] char* format_u64(std::uint64_t value, char* end);
[[nodiscard]] char* format_hex(std::uint64_t value, char* end); // "0x..."

// Builds "<directory>/crash-<seconds>-<pid><suffix>" into `out` (k_max_path
// characters); false when it does not fit. The report is written to the
// ".txt.partial" name and renamed to ".txt" when complete.
[[nodiscard]] bool report_path(std::uint64_t seconds, std::uint64_t pid, PathChar* out,
                               const char* suffix = ".txt");

void emit_text(Emit emit, void* sink, const char* text);
void emit_u64(Emit emit, void* sink, std::uint64_t value);
void emit_hex(Emit emit, void* sink, std::uint64_t value);

// "quat-3d crash report", time, pid and build lines.
void emit_header(Emit emit, void* sink, std::uint64_t seconds, std::uint64_t pid);
// "--- log (last N lines) ---" and the tail, then "--- end ---".
void emit_tail_and_end(Emit emit, void* sink);

// Platform part of install_crash_handler (handlers, alternate stack).
[[nodiscard]] std::expected<void, Error> install_platform();

// Platform part of crash_thread_enter / crash_thread_exit (the calling
// thread's alternate stack); the common part counts nesting.
void thread_enter_platform();
void thread_exit_platform();

// How many bytes of `s` (at most `max`) end on a UTF-8 character boundary:
// a cut inside a multi-byte character backs off to its start.
[[nodiscard]] std::size_t utf8_prefix(const char* s, std::size_t size, std::size_t max);

} // namespace engine::core::crash_detail
