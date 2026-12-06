#pragma once

// Where metas live and which folders are assets: the two owner questions of
// docs/design/asset-db.md §12 (Q1, Q2) are each answered by exactly ONE
// function here, so the owner's answer is a local change.
//
//  - Q1 `meta_path_for`: a visible `<file>.meta` beside the file (recommended).
//    The alternative is a hidden `.quat/meta/<mirror path>` tree; then this
//    function, `is_meta_path` and `asset_path_of_meta` change, and the scan
//    (scan.cpp, `walk_roots`) additionally lists that tree.
//  - Q2 `is_asset_folder`: only folders that carry a `<folder>.meta`, such as
//    terrain texture sets (recommended). The alternative is "every folder".
//
// All paths are project-relative, UTF-8, generic separators (`/`).

#include <expected>
#include <functional>
#include <string>
#include <string_view>

namespace engine::asset_db {

// Q1. The project-relative path of the meta of `asset_path` (a file or a
// folder).
[[nodiscard]] std::string meta_path_for(std::string_view asset_path);

// Is `path` a meta file (so never an asset itself)?
[[nodiscard]] bool is_meta_path(std::string_view path);

// The asset a meta describes (inverse of meta_path_for); empty for a path that
// is not a meta.
[[nodiscard]] std::string asset_path_of_meta(std::string_view meta_path);

// Q2. Is the folder `folder_path` an asset? `has_meta` says whether a given
// project-relative file exists (the scan answers from its directory walk).
using FileExists = std::function<bool(std::string_view path)>;
[[nodiscard]] bool is_asset_folder(std::string_view folder_path, const FileExists& has_meta);

// Hidden entries (a component starting with '.'), `.quat/` included, are never
// assets.
[[nodiscard]] bool is_hidden_path(std::string_view path);

// A request's path as the index spells it: `\` becomes `/`, `.` and repeated
// separators go, `..` is resolved lexically. Errors: empty, absolute (a leading
// separator or a drive), a ':' or NUL, or a `..` above the root.
[[nodiscard]] std::expected<std::string, std::string> normalize_asset_path(std::string_view path);

// The key paths are compared by: ASCII case folded, so two paths that differ
// only in case collide (they are one file on case-insensitive volumes).
[[nodiscard]] std::string path_key(std::string_view path);

} // namespace engine::asset_db
