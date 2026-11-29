#pragma once

// Crash-safe file replacement: after write_file_durably returns, `path` holds
// either its previous contents or all of `bytes`, never a mix, even if the
// process or the machine dies at any point.
//
// The steps are the standard ones (see e.g. the SQLite atomic-commit
// document, sqlite.org/atomiccommit.html, and LWN's "Ensuring data reaches
// disk", lwn.net/Articles/457667): write a temporary file in the same
// directory, flush it to stable storage (fsync; F_FULLFSYNC on macOS, where
// fsync stops at the drive's cache; FlushFileBuffers on Windows), rename it
// over the target (MoveFileExW with MOVEFILE_WRITE_THROUGH on Windows), then
// fsync the directory so the rename itself survives a power loss (POSIX; on
// Windows the write-through move covers it).
//
// A crash between creating and renaming the temporary file leaves it behind:
// remove_stale_temp_files deletes those leftovers.

#include <chrono>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <span>

#include "engine/core/error.hpp"

namespace engine::core {

// Replaces `path` with `bytes` as above. Creates missing parent directories.
// The temporary file is `<path>.tmp-<pid>-<n>`.
[[nodiscard]] std::expected<void, Error>
write_file_durably(const std::filesystem::path& path, std::span<const std::byte> bytes);

// Deletes `<path>.tmp-*` files in `path`'s directory that were last written
// at least `min_age` ago (younger ones may belong to a writer still at work,
// in this or another process). Returns how many were removed; errors are
// ignored (a leftover only costs disk space).
std::size_t remove_stale_temp_files(const std::filesystem::path& path,
                                    std::chrono::seconds min_age);

} // namespace engine::core
