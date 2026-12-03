#pragma once

// Shared between confined_file_posix.cpp and confined_file_win32.cpp.

#include <cstddef>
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

// Runs the test hook, if one is set.
void step(std::size_t index);

// Symbolic links followed in one walk before giving up (Linux's limit).
inline constexpr int max_link_hops = 40;
// Times a read or write restarts its walk when the target changed between
// resolving and opening it.
inline constexpr int max_attempts = 8;

} // namespace engine::core::confined
