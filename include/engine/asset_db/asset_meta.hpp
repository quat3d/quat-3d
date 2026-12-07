#pragma once

// The `.meta` sidecar (docs/design/asset-db.md §4.1):
//
//   { "format": 1, "guid": "<32 hex>", "kind": "model", "import": { ... } }
//
// `kind` is asset_kind_name of the file's extension kind (or "folder" for an
// asset folder, Q2); a mismatch is an error, the file was replaced by another
// type. Unknown keys are errors. A meta is read through read_confined (64 KiB
// cap) and written through write_confined (temp file + rename).

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/guid.hpp"
#include "engine/core/error.hpp"

namespace engine::asset_db {

inline constexpr int           k_meta_format = 1;
inline constexpr std::uint64_t k_meta_max_bytes = 64ULL << 10U;
inline constexpr std::size_t   k_meta_max_depth = 32; // [ and { nesting, the document included

// The deepest [ / { nesting in `text`, outside strings, counted without
// recursion (untrusted JSON must not reach a recursive dump or visitor).
[[nodiscard]] std::size_t json_nesting_depth(std::string_view text);

// What an asset is: the extension's kind, or a folder that carries a meta.
struct AssetType {
    asset::AssetKind kind = asset::AssetKind::other;
    bool             folder = false;
    [[nodiscard]] auto operator<=>(const AssetType&) const = default;
};

// "model", "texture", ... or "folder".
[[nodiscard]] std::string type_name(AssetType type);

// May a file whose extension says `expected` carry a meta of type `written`?
// Equal, or the two content-checked pairs asset.list also settles by looking
// inside: .json is data or scene, a glTF is a model or an animation.
[[nodiscard]] bool type_matches(AssetType expected, AssetType written);

struct AssetMeta {
    Guid           guid;
    AssetType      type;
    nlohmann::json import = nlohmann::json::object(); // per-kind overrides (schemas arrive with E2.4)
};

// Parses a meta's bytes for a file whose extension says `expected`. Errors name
// the problem without the file (callers add it): truncated or non-JSON text, a
// newer format, a malformed or null GUID, an unknown key, a mismatched kind,
// more than k_meta_max_bytes, nesting deeper than k_meta_max_depth.
[[nodiscard]] std::expected<AssetMeta, core::Error> parse_meta(std::span<const std::byte> bytes,
                                                               AssetType expected);

// The meta's text: keys in the documented order, two-space indent, newline at
// the end. Deterministic, so a rewrite of an unchanged meta is byte-identical.
[[nodiscard]] std::string serialize_meta(const AssetMeta& meta);

} // namespace engine::asset_db
