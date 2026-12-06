#pragma once

// `.quat/assetdb.cache`: one line per managed asset — the asset's path, the
// size and mtime of its `.meta`, the GUID and the type — so a warm scan stats
// the metas and parses none that is unchanged. Text with a trailing XXH64 of
// the body; anything that does not parse, or does not match its hash, is
// treated as no cache at all (a cold scan), never an error. The cache is
// derived data: deleting it loses nothing.

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/asset_db/asset_meta.hpp"

namespace engine::asset_db {

struct CacheRecord {
    std::int64_t size = 0;  // of the meta file
    std::int64_t mtime = 0; // of the meta file, file_clock ticks
    Guid         guid;
    AssetType    type;
};

struct CacheFile {
    std::unordered_map<std::string, CacheRecord> records; // keyed by the asset's path
    std::string                                  bytes;   // as read (to skip a rewrite of an equal cache)
};

// Missing, oversize, corrupt or of another version: an empty CacheFile.
[[nodiscard]] CacheFile load_cache(const std::filesystem::path& project_root);

// The canonical text of `records` (sorted by path).
[[nodiscard]] std::string serialize_cache(const std::unordered_map<std::string, CacheRecord>& records);

} // namespace engine::asset_db
