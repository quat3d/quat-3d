#pragma once

// The directory walk of a scan: what the roots hold, by stat only (no file is
// opened). Hidden entries (and so `.quat/`) are skipped, directory symlinks are
// not followed, and file symlinks that resolve outside the project are left out
// (asset.list's rules).

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/asset_db/asset_index.hpp"

namespace engine::asset_db {

struct MetaStat {
    std::int64_t size = 0;
    std::int64_t mtime = 0; // file_clock ticks
};

struct WalkResult {
    std::vector<std::string>                   files;   // asset files (an asset kind by extension)
    std::vector<std::string>                   folders; // every folder (Q2 decides which are assets)
    std::unordered_map<std::string, MetaStat>  metas;   // meta path -> stat
    std::vector<Diagnostic>                    diagnostics;
};

// Walks each of `roots` (project-relative folders; missing ones are skipped).
// This is the one place that lists where metas are (Q1): with a hidden meta
// tree it would also list that tree.
[[nodiscard]] WalkResult walk_roots(const std::filesystem::path& project_root,
                                    const std::vector<std::string>& roots);

} // namespace engine::asset_db
