#pragma once

// Confining untrusted project-relative paths (scene files, game.json, remote
// requests) to a root directory. A path from outside the process may name
// anything; these make sure it stays under the project it belongs to.

#include <expected>
#include <filesystem>
#include <string_view>

#include "engine/core/error.hpp"

namespace engine::core {

// Resolves a client-supplied project-relative path (UTF-8) under `root`:
// rejects empty, absolute and rooted paths and any `..` that escapes the root
// (lexically, and again after resolving symlinks of the existing prefix).
// Returns root / the normalised path.
[[nodiscard]] std::expected<std::filesystem::path, Error>
confine_to_root(const std::filesystem::path& root, std::string_view relative);

// A path written in project data — an asset a scene file references, a file a
// remote request names: relative to `root`, or absolute and inside it.
struct ProjectPath {
    std::filesystem::path absolute;            // root / relative
    std::filesystem::path relative;            // normalised, relative to root
    bool                  was_absolute = false; // written as an absolute path
};

// Resolves `written` (UTF-8) under `root`. An absolute path must name a file
// inside the root: it is matched lexically first, then in resolved form, so
// a root reached through a symlink (macOS /var -> /private/var) or spelled
// differently (Windows drive-letter case, the \\?\ prefix, 8.3 names)
// still matches. The project-relative result is then confined exactly like
// confine_to_root (`..`, and symlinks of the existing prefix that point out
// of the root). Errors say what is wrong, not which field: callers prefix
// the field and the path.
[[nodiscard]] std::expected<ProjectPath, Error>
resolve_project_path(const std::filesystem::path& root, std::string_view written);

// `root` when `file` (absolute, or relative to the working directory) lies
// inside it, symlinks resolved; else an empty path. For a file an operator
// named directly (QUAT_GLTF): confine what it references to the project when
// it is a project file, and to the default rule for that file otherwise.
[[nodiscard]] std::filesystem::path root_if_inside(const std::filesystem::path& root,
                                                   const std::filesystem::path& file);

// The path of `path` relative to `root` when it lies inside it (both made
// absolute and normalised; lexical, no filesystem access), else empty.
[[nodiscard]] std::filesystem::path relative_inside(const std::filesystem::path& root,
                                                    const std::filesystem::path& path);

} // namespace engine::core
