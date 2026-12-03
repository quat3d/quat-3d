#pragma once

// Shared between confined_file_posix.cpp and confined_file_win32.cpp.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/confined_file.hpp"

namespace engine::core::confined {

[[nodiscard]] inline std::unexpected<ConfinedError> fail(ConfinedError::Kind kind,
                                                         std::string message) {
    return std::unexpected(ConfinedError{kind, std::move(message)});
}

// The lexically normalised components of `relative` (confine_to_root's
// rules), as native path elements.
[[nodiscard]] std::expected<std::vector<std::filesystem::path>, ConfinedError>
split_relative(std::string_view relative);

// A Windows link as stored in its reparse data (the "substitute name"), sorted
// by where it leads. Pure string logic, so it is tested on every platform.
struct LinkTarget {
    enum class Kind : std::uint8_t {
        relative, // continue from the link's own directory
        absolute, // a DOS path ("C:\\dir"), to be mapped into the root
        refused,  // a share, device, pipe or volume path: never opened
    };
    Kind         kind = Kind::refused;
    std::wstring path; // relative, absolute
    std::string  why;  // refused: what it points at
};
// `relative_flag`: SYMLINK_FLAG_RELATIVE (junctions never have it).
[[nodiscard]] LinkTarget classify_link_target(std::wstring_view substitute, bool relative_flag);

#if defined(_WIN32)
// Win32 name rules a component must not trip (#434): `:` names an alternate
// data stream, DOS device names open a device, and Win32 strips a trailing
// dot or space.
[[nodiscard]] bool reserved_on_windows(const std::filesystem::path& part);
#endif

// Runs the test hook, if one is set.
void step(std::size_t index);

// Symbolic links followed in one walk before giving up (Linux's limit).
inline constexpr int max_link_hops = 40;
// Times a read or write restarts its walk when the target changed between
// resolving and opening it.
inline constexpr int max_attempts = 8;

} // namespace engine::core::confined
