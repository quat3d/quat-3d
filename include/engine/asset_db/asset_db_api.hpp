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

// Re-scans the project so an answer reflects files an editor, git or an agent
// changed on disk. Writes nothing: no meta, no cache; a copy's duplicate GUID
// is reported under a provisional one with a warning (asset_mint stores it).
// Each call scans in full (the cache is only written by writers), which is an
// E2.2 item before loaders depend on it.
[[nodiscard]] std::expected<void, ApiError> refresh(AssetDatabase& db);

// {path | guid} -> {guid, path, kind, managed, import, folder?, warnings?}.
// A file without a meta is {path, kind, managed: false, guid: null}. Read-only.
[[nodiscard]] std::expected<nlohmann::json, ApiError> asset_info(AssetDatabase& db, const nlohmann::json& params);

// {path} -> {guid, path, kind, created}: gives an asset file (or a folder, which
// makes it an asset folder) a `.meta`. Idempotent: `created` is false when it
// already had one.
[[nodiscard]] std::expected<nlohmann::json, ApiError> asset_mint(AssetDatabase& db, const nlohmann::json& params);

// {path | guid, import} -> {guid, path, kind, import, changed, settings?, cook?, stale}:
// replaces the asset's import settings (ROADMAP E2.4). `import` is validated
// against the kind's schema (import_settings.hpp), stored as overrides of the
// defaults only, and written to the `.meta`; {} restores the defaults. `settings`
// is every setting with defaults filled in; for a model, `cook` is the state of
// its cooked file under cooked/ (uncooked | cooked | stale) and `stale` is true
// when that cook no longer matches. `recook: true` (models) starts the re-cook as
// a job and adds `job` (see asset_cook_job), or `recook_error` when quat-cook
// cannot be started. Kinds without settings accept only {}.
[[nodiscard]] std::expected<nlohmann::json, ApiError> asset_set_import(AssetDatabase& db, const nlohmann::json& params);

// {id?, cancel?} -> a re-cook job's state {id, path, state: running | done | failed |
// cancelled, error?, output?}, or {jobs: [...]} without an id (cook_jobs.hpp).
// `cancel: true` stops a running job. The job comes from asset_set_import's
// `recook`.
[[nodiscard]] std::expected<nlohmann::json, ApiError> asset_cook_job(AssetDatabase& db, const nlohmann::json& params);

// {refs: [ref...]} -> {resolved: [{guid, path, state, managed, kind?}]}. A ref is
// a path string, "guid:<hex>", or {guid?, path?}; `state` is ok, stale_hint or
// missing (docs §4.2, D4).
[[nodiscard]] std::expected<nlohmann::json, ApiError> asset_resolve(AssetDatabase& db, const nlohmann::json& params);

} // namespace engine::asset_db
