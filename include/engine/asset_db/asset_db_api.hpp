#pragma once

// The JSON surface of the asset database: one implementation behind the remote
// methods (`asset.info`, `asset.resolve`), the quat-mcp tools that wrap them and
// the Lua `assets` table (docs/design/asset-db.md D10, MCP parity). Parameters
// are untrusted: every field is read through core::JsonFields, and errors name
// the field so a model can correct the call.

#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/asset_db/asset_database.hpp"

namespace engine::asset_db {

struct ApiError {
    enum class Kind : std::uint8_t { invalid_params, not_found, failed };
    Kind        kind = Kind::failed;
    std::string message;
};

// The database of a project, created on first use and shared by every caller in
// the process (remote handlers and scripts see one index). Keyed by the lexically
// normalised root.
[[nodiscard]] std::shared_ptr<AssetDatabase> shared_database(const std::filesystem::path& project_root);

// Re-scans the project (a warm scan stats the metas and parses none that is
// unchanged) so an answer reflects files an editor, git or an agent changed on
// disk. Does not mint; D7's duplicate repair applies.
[[nodiscard]] std::expected<void, ApiError> refresh(AssetDatabase& db);

// {path | guid, mint?} -> {guid, path, kind, managed, import, folder?, warnings?}.
// A file without a meta is {path, kind, managed: false, guid: null} unless
// `mint` is true, which writes its `.meta` first.
[[nodiscard]] std::expected<nlohmann::json, ApiError> asset_info(AssetDatabase& db, const nlohmann::json& params);

// {refs: [ref...]} -> {resolved: [{guid, path, state, managed, kind?}]}. A ref is
// a path string, "guid:<hex>", or {guid?, path?}; `state` is ok, stale_hint or
// missing (docs §4.2, D4).
[[nodiscard]] std::expected<nlohmann::json, ApiError> asset_resolve(AssetDatabase& db, const nlohmann::json& params);

} // namespace engine::asset_db
