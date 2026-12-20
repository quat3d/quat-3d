#pragma once

// The JSON surface of prefabs (ROADMAP E3.1, docs/design/prefabs.md §8, D11): one implementation
// behind the remote methods `prefab.read` and `prefab.create_variant`, the Lua `prefabs` table and
// quat-mcp's tools. Parameters are untrusted and read through core::JsonFields; errors name the
// parameter, node path and component.

#include <expected>
#include <filesystem>
#include <memory>

#include <nlohmann/json.hpp>

#include "engine/asset_db/asset_db_api.hpp"
#include "engine/prefab/library.hpp"

namespace engine::prefab {

// The library of a project, created on first use and shared by every caller in the process
// (keyed by the lexically normalised root), over the shared asset database.
[[nodiscard]] std::shared_ptr<PrefabLibrary> shared_library(const std::filesystem::path& project_root);

// {prefab, resolved? = false} -> {guid, path, variant: bool, document, chain: [{guid, path}],
//   resolved?: {nodes: [{path, parent?, name, components, origin}], node_count, hash, diagnostics}}.
// `prefab` is a path, "guid:<hex>" or {guid?, path?}. Read-only.
[[nodiscard]] std::expected<nlohmann::json, asset_db::ApiError> prefab_read_call(const std::filesystem::path& project_root,
                                                                                 const nlohmann::json&        params);

// {base, path, overrides? = {overrides?, added?, removed?}} -> {guid, path, base: {guid, path}}.
// Writes `path` (a *.prefab.json under an asset root, which must not exist) as a variant of `base`
// and gives it a `.meta`. The patch is checked by resolving the variant first: nothing is written
// for one that does not apply.
[[nodiscard]] std::expected<nlohmann::json, asset_db::ApiError> prefab_create_variant_call(const std::filesystem::path& project_root,
                                                                                           const nlohmann::json&        params);

} // namespace engine::prefab
