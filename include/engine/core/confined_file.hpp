#pragma once

// Reading and writing files under a root without a check-then-use race
// (#385). core::confine_to_root decides on the resolved path and hands back
// another (unresolved) one to open; a directory swapped for a symlink in
// between escapes the root. These functions never open by a path that was
// checked earlier: what they open is what they confine.
//
// POSIX: the path is walked one component at a time from a descriptor of the
// root, each component opened with openat(..., O_NOFOLLOW) relative to the
// directory opened before it. Symbolic links met on the way are read
// (readlinkat) and followed inside the same walk, so a link that stays in the
// root works and one that leaves it (an absolute target outside, or `..`
// above the root) is refused; `..` pops the walk's own directory stack and
// never asks the file system for a parent. This is the user-space form of
// openat2(2)'s RESOLVE_BENEATH, as Go's os.Root does it
// (go.dev/blog/osroot, Go 1.24).
//
// Windows: reads open the file and check the opened handle's final path
// (GetFinalPathNameByHandleW) against the root's before reading. Writes open
// every directory on the way without FILE_SHARE_DELETE, refusing reparse
// points (FILE_FLAG_OPEN_REPARSE_POINT), so none can be renamed or replaced
// while the file is written; each must resolve inside the root.
//
// `relative` follows confine_to_root's rules (UTF-8, not empty, not absolute,
// no `..` that leaves the root). The root itself is trusted (an operator or
// the engine chose it), symlinks in its own path included.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::core {

struct ConfinedError {
    enum class Kind : std::uint8_t {
        invalid,     // the path itself is malformed (empty, absolute, NUL, ...)
        escapes,     // it leaves the root (`..`, or a symlink pointing out)
        not_found,   // a component does not exist
        not_regular, // the target is a directory, device, FIFO, ...
        too_large,   // over the caller's byte limit
        io,          // anything else the OS reported
    };
    Kind        kind = Kind::io;
    std::string message; // what is wrong, without the path (callers add it)

    [[nodiscard]] Error error() const { return Error{message}; }
};

// The whole regular file `relative` under `root`, if at most `max_bytes`.
[[nodiscard]] std::expected<std::vector<std::byte>, ConfinedError>
read_confined(const std::filesystem::path& root, std::string_view relative, std::uint64_t max_bytes);

// Replaces (or creates) `relative` under `root` with `bytes` crash-safely, as
// write_file_durably does (temporary file in the same directory, flushed,
// renamed over the target). Missing directories inside the root are created.
// A symlink at the target itself is replaced, never written through.
[[nodiscard]] std::expected<void, ConfinedError>
write_confined(const std::filesystem::path& root, std::string_view relative,
               std::span<const std::byte> bytes);

namespace detail {
// Test hook: called with a step counter before each component is opened, so
// a test can swap a directory for a symlink between the steps. Not
// thread-safe; set it only in tests and reset it to nullptr afterwards.
using ConfineStepHook = void (*)(void* user, std::size_t step);
void set_confine_step_hook(ConfineStepHook hook, void* user);
} // namespace detail

} // namespace engine::core
