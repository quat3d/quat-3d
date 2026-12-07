#pragma once

// `assets.index`: what a packaged game carries instead of `.meta` files
// (docs/design/asset-db.md D9, §4.3). One record per packaged asset — GUID,
// packaged path, kind and a hash of its import settings — sorted by path, as
// JSON with a trailing XXH64 of the body:
//
//   {"assets":[{"guid":"…","import":"0000000000000000","kind":"texture","path":"assets/a.png"},…],"format":1}
//   #xxh64 <16 hex digits>
//
// The player builds its AssetDatabase from it without scanning. The file is
// parsed defensively (it is data on disk): size and record caps, the hash, a
// strict schema, strictly increasing paths and unique GUIDs and path keys, and a
// nesting cap before anything else reads it.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "engine/asset_db/asset_meta.hpp"
#include "engine/core/error.hpp"

namespace engine::asset_db {

inline constexpr std::string_view  k_asset_index_name = "assets.index";
inline constexpr int               k_asset_index_format = 1;
inline constexpr std::uint64_t     k_asset_index_max_bytes = 256ULL << 20U;
inline constexpr std::size_t       k_asset_index_max_records = 2'000'000;
inline constexpr std::size_t       k_asset_index_max_depth = 4;

struct PackagedAsset {
    Guid          guid;
    std::string   path; // project-relative, as shipped
    AssetType     type;
    std::uint64_t import_hash = 0; // import_settings_hash of the meta's `import`

    [[nodiscard]] bool operator==(const PackagedAsset&) const = default;
};

// XXH64 of the canonical dump of an `import` object; 0 for an empty one (the
// defaults), so a project with no overrides has all-zero hashes.
[[nodiscard]] std::uint64_t import_settings_hash(const nlohmann::json& import);

// The file's bytes for `records` (sorted by path first; the caller's order does
// not matter). Precondition: unique GUIDs and paths (parse_asset_index checks
// them on the way back in).
[[nodiscard]] std::string serialize_asset_index(std::vector<PackagedAsset> records);

// Parses and validates; every error says what is wrong.
[[nodiscard]] std::expected<std::vector<PackagedAsset>, core::Error>
parse_asset_index(std::span<const std::byte> bytes);

} // namespace engine::asset_db
