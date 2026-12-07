#pragma once

// The JSON surface of moving, deleting and duplicating assets (ROADMAP E2.5,
// docs/design/asset-db.md D7, D10): one implementation behind the remote methods
// `asset.move`, `asset.delete`, `asset.duplicate`, the Lua `assets` table and
// quat-mcp's tools. Parameters are untrusted and read through core::JsonFields.
// Deleting needs the referrer search of the scene layer, so these live beside
// asset_references_call rather than in engine_asset_db.

#include <expected>
#include <filesystem>

#include <nlohmann/json.hpp>

#include "engine/asset_db/asset_db_api.hpp"
#include "engine/scene/asset_migrate.hpp"

namespace engine::scene {

// {from, to} (files or folders, project-relative) -> {moved: [{guid?, from, to}]}.
// The file and its `.meta` move together; references are GUIDs, so nothing else
// is rewritten.
[[nodiscard]] std::expected<nlohmann::json, asset_db::ApiError>
asset_move_call(const std::filesystem::path& project_root, const nlohmann::json& params);

// {path | guid, force? = false} -> {deleted: true, path, assets: [{guid?, path}], trash}
// or, while something references it and `force` is not set, {deleted: false, path,
// assets, referenced_by: {scenes: [{scene, sites}], scripts: [...]}} with nothing
// touched. A deleted asset is kept under `.quat/trash/<trash>/` until the engine next
// starts.
[[nodiscard]] std::expected<nlohmann::json, asset_db::ApiError>
asset_delete_call(const std::filesystem::path& project_root, const nlohmann::json& params);

// {from, to} -> {created: [{guid?, from, to}]}: copies with fresh GUIDs.
[[nodiscard]] std::expected<nlohmann::json, asset_db::ApiError>
asset_duplicate_call(const std::filesystem::path& project_root, const nlohmann::json& params);

// What `asset_delete_call` lists: the managed assets at `path` (the asset, or a
// folder's contents) and, when `path` is an unmanaged file, itself. For the editor.
[[nodiscard]] std::vector<std::string> assets_at(const asset_db::AssetDatabase& db, const std::string& path);

} // namespace engine::scene
