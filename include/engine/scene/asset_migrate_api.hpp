#pragma once

// The JSON surface of asset migration and referrer search, shared by the remote
// methods (`asset.migrate`, `asset.references`), the Lua `assets` table and
// quat-mcp's tools (docs/design/asset-db.md D10). Parameters are untrusted and
// read through core::JsonFields.

#include <expected>
#include <filesystem>

#include <nlohmann/json.hpp>

#include "engine/asset_db/asset_db_api.hpp"

namespace engine::scene {

// {dry_run? = true} -> {dry_run, changed, minted: [path...], minted_total, scenes:
// [{path, version_from, references}], warnings: [...]}. With dry_run false it
// writes: a `.meta` for every asset without one, scene files in format 3.
[[nodiscard]] std::expected<nlohmann::json, asset_db::ApiError>
asset_migrate_call(const std::filesystem::path& project_root, const nlohmann::json& params);

// {path | guid} -> {guid?, path, scenes: [{scene, sites: [...]}], scripts: [...], truncated?}.
[[nodiscard]] std::expected<nlohmann::json, asset_db::ApiError>
asset_references_call(const std::filesystem::path& project_root, const nlohmann::json& params);

} // namespace engine::scene
