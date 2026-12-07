// asset.info, asset.mint, asset.resolve, asset.set_import, asset.cook_job, asset.references and asset.migrate (ROADMAP E2.1/E2.3/E2.4, docs/design/asset-db.md §7): an
// asset's identity — GUID, current path, kind, import settings — and the
// resolution of references (GUID + path hint) to current paths. The logic is
// engine/asset_db/asset_db_api.hpp, shared with the Lua `assets` table; this
// file only maps its errors to RPC codes.

#include "engine/asset_db/asset_db_api.hpp"
#include "engine/scene/asset_migrate_api.hpp"
#include "engine/scene/asset_ops_api.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] std::unexpected<RpcError> rpc_error(const asset_db::ApiError& e) {
    using Kind = asset_db::ApiError::Kind;
    switch (e.kind) {
    case Kind::invalid_params: return rpc_fail(rpc_code::invalid_params, e.message);
    case Kind::not_found: return rpc_fail(rpc_code::not_found, e.message);
    case Kind::failed: break;
    }
    return rpc_fail(rpc_code::failed, e.message);
}

using Api = std::expected<Json, asset_db::ApiError> (*)(asset_db::AssetDatabase&, const Json&);

[[nodiscard]] RpcResult call(Context& ctx, Api api, const Json& params) {
    if (!ctx.services.project_root) return unavailable("project file access");
    const auto db = asset_db::shared_database(ctx.services.project_root());
    auto       out = api(*db, params);
    if (!out) return rpc_error(out.error());
    return std::move(*out);
}

using ProjectApi = std::expected<Json, asset_db::ApiError> (*)(const std::filesystem::path&, const Json&);

// The methods that work on the whole project (scenes, scripts), not on the index.
[[nodiscard]] RpcResult call_project(Context& ctx, ProjectApi api, const Json& params) {
    if (!ctx.services.project_root) return unavailable("project file access");
    auto out = api(ctx.services.project_root(), params);
    if (!out) return rpc_error(out.error());
    return std::move(*out);
}

} // namespace

void register_asset_db_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("asset.info",
                      "An asset's identity: {path | guid} -> {guid, path, kind, managed, import, folder?, warnings?}. "
                      "A file without a .meta answers {managed: false, guid: null}; asset.mint gives it one.",
                      [ctx](const Json& p) { return call(*ctx, &asset_db::asset_info, p); });
    server.add_method("asset.mint",
                      "Gives an asset file a .meta (a stable GUID): {path} -> {guid, path, kind, created}. "
                      "Idempotent; a folder becomes an asset folder.",
                      [ctx](const Json& p) { return call(*ctx, &asset_db::asset_mint, p); });
    server.add_method("asset.references",
                      "What references an asset: {path | guid} -> {guid?, path, scenes: [{scene, sites: [...]}], "
                      "scripts: [...], truncated?}. Scenes by reference site (entity and field), scripts by "
                      "a literal naming the path or GUID.",
                      [ctx](const Json& p) { return call_project(*ctx, &scene::asset_references_call, p); });
    server.add_method("asset.migrate",
                      "Moves a project to asset identities: {dry_run? = true} -> {dry_run, changed, minted, "
                      "minted_total, scenes: [{path, version_from, references}], scenes_total, warnings}. "
                      "Gives every asset a .meta and rewrites scene files to format 3 ({guid, path} "
                      "references); idempotent. dry_run false writes; scripts' string paths are left alone.",
                      [ctx](const Json& p) { return call_project(*ctx, &scene::asset_migrate_call, p); });
    server.add_method("asset.move",
                      "Moves or renames an asset file or folder: {from, to} -> {moved: [{guid?, from, to}], "
                      "moved_total}. The file and its .meta move together (both or neither); references are "
                      "GUIDs, so no scene is rewritten. A file keeps its kind (the extension), a .gltf that "
                      "names external files stays in their folder (move the folder), and nothing is "
                      "overwritten.",
                      [ctx](const Json& p) { return call_project(*ctx, &scene::asset_move_call, p); });
    server.add_method("asset.duplicate",
                      "Copies an asset file or folder: {from, to} -> {created: [{guid, from, to}], "
                      "created_total}. Every copy gets a fresh GUID and keeps the import settings.",
                      [ctx](const Json& p) { return call_project(*ctx, &scene::asset_duplicate_call, p); });
    server.add_method("asset.delete",
                      "Deletes an asset file or folder with its .meta: {path | guid, force? = false} -> "
                      "{deleted: true, path, assets: [{guid, path}], trash} or, while scenes or scripts "
                      "still reference it, {deleted: false, referenced_by: {scenes, scripts}} with nothing "
                      "touched; force: true deletes anyway (those references become missing). Deleted files "
                      "are kept under .quat/trash until the engine next starts.",
                      [ctx](const Json& p) { return call_project(*ctx, &scene::asset_delete_call, p); });
    server.add_method("asset.set_import",
                      "Changes an asset's import settings: {path | guid, import: {key: value}, recook?} -> "
                      "{guid, path, kind, import, changed, settings?, cook?, stale, job?}. import replaces the stored "
                      "overrides ({} restores the defaults; unknown keys and bad values are errors naming the known "
                      "ones). Models cook with these settings: stale says the cooked file under cooked/ is out of "
                      "date; recook: true starts the re-cook as a job (asset.cook_job).",
                      [ctx](const Json& p) { return call(*ctx, &asset_db::asset_set_import, p); });
    server.add_method("asset.cook_job",
                      "A re-cook started by asset.set_import {recook: true}: {id?, cancel?} -> {id, path, state: "
                      "running | done | failed | cancelled, error?, output?}; without an id {jobs: [...]}.",
                      [ctx](const Json& p) { return call(*ctx, &asset_db::asset_cook_job, p); });
    server.add_method("asset.resolve",
                      "Resolves references to current paths: {refs: [path | \"guid:<hex>\" | {guid?, path?}]} -> "
                      "{resolved: [{guid, path, state: ok|stale_hint|missing, managed, kind?}]}.",
                      [ctx](const Json& p) { return call(*ctx, &asset_db::asset_resolve, p); });
}

} // namespace engine::remote::world
