// The Lua `assets` table (ROADMAP E2.1, docs/design/asset-db.md §7): assets.info
// and assets.resolve, through the same JSON surface as the remote asset.info /
// asset.resolve methods (engine/asset_db/asset_db_api.hpp) — see
// docs/scripting.md.

#include <nlohmann/json.hpp>

#include "engine/asset_db/asset_db_api.hpp"
#include "engine/scene/asset_migrate_api.hpp"
#include "engine/scene/asset_ops_api.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

namespace {

using Api = std::expected<nlohmann::json, asset_db::ApiError> (*)(asset_db::AssetDatabase&, const nlohmann::json&);

// fn(spec) -> the answer as a Lua table; failures raise a Lua error naming the call.
Result<sol::object> call(ApiContext& ctx, lua_State* L, Api api, const sol::object& spec, const char* name) {
    if (ctx.services.project_root.empty()) return fail(std::string(name) + ": the game has no project folder");
    nlohmann::json params = nlohmann::json::object();
    if (spec.valid() && spec.get_type() != sol::type::lua_nil) {
        auto json = lua_to_json(spec, true);
        if (!json.value) return fail(std::string(name) + ": " + json.value.error().message);
        params = std::move(*json.value);
    }
    const auto db = asset_db::shared_database(ctx.services.project_root);
    auto       out = api(*db, params);
    if (!out) return fail(std::string(name) + ": " + out.error().message);
    return json_to_lua(L, *out);
}

using ProjectApi = std::expected<nlohmann::json, asset_db::ApiError> (*)(const std::filesystem::path&, const nlohmann::json&);

// The same for the calls that work on the whole project (scenes, scripts).
Result<sol::object> call_project(ApiContext& ctx, lua_State* L, ProjectApi api, const sol::object& spec, const char* name) {
    if (ctx.services.project_root.empty()) return fail(std::string(name) + ": the game has no project folder");
    nlohmann::json params = nlohmann::json::object();
    if (spec.valid() && spec.get_type() != sol::type::lua_nil) {
        auto json = lua_to_json(spec, true);
        if (!json.value) return fail(std::string(name) + ": " + json.value.error().message);
        params = std::move(*json.value);
    }
    auto out = api(ctx.services.project_root, params);
    if (!out) return fail(std::string(name) + ": " + out.error().message);
    return json_to_lua(L, *out);
}

} // namespace

void register_assets(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State* L = vm.state();
    sol::table assets(L, sol::create);
    // assets.info{path = "assets/crate.glb"} or {guid = "5f0c..."}
    assets.set("info", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call(*ctx, s.lua_state(), asset_db::asset_info, spec, "assets.info");
               }));
    // assets.mint{path = "assets/crate.glb"}: gives a file a .meta (idempotent)
    assets.set("mint", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call(*ctx, s.lua_state(), asset_db::asset_mint, spec, "assets.mint");
               }));
    // assets.move{from = "assets/a.png", to = "assets/props/a.png"}: a file or folder with its .meta
    assets.set("move", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call_project(*ctx, s.lua_state(), scene::asset_move_call, spec, "assets.move");
               }));
    // assets.duplicate{from = "assets/a.png", to = "assets/b.png"}: copies with fresh GUIDs
    assets.set("duplicate", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call_project(*ctx, s.lua_state(), scene::asset_duplicate_call, spec, "assets.duplicate");
               }));
    // assets.delete{path = "assets/a.png", force = false}: refuses while referenced unless forced
    assets.set("delete", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call_project(*ctx, s.lua_state(), scene::asset_delete_call, spec, "assets.delete");
               }));
    // assets.set_import{path = "assets/tree.glb", import = {lods = 3}, recook = false}: the import
    // settings (replaces the stored overrides; {} restores the defaults)
    assets.set("set_import", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call(*ctx, s.lua_state(), asset_db::asset_set_import, spec, "assets.set_import");
               }));
    // assets.cook_job{id = "cook-1", cancel = false}: a re-cook started with recook = true
    assets.set("cook_job", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call(*ctx, s.lua_state(), asset_db::asset_cook_job, spec, "assets.cook_job");
               }));
    // assets.references{path = "assets/crate.glb"} or {guid = "..."}: the scenes and scripts that name it
    assets.set("references", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call_project(*ctx, s.lua_state(), scene::asset_references_call, spec, "assets.references");
               }));
    // assets.migrate{dry_run = true}: .meta for every asset, scenes to format 3 (dry_run = false writes)
    assets.set("migrate", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call_project(*ctx, s.lua_state(), scene::asset_migrate_call, spec, "assets.migrate");
               }));
    // assets.resolve{refs = {"assets/a.png", "guid:5f0c...", {guid = "...", path = "..."}}}
    assets.set("resolve", bind(L, [ctx](sol::object spec, sol::this_state s) {
                   return call(*ctx, s.lua_state(), asset_db::asset_resolve, spec, "assets.resolve");
               }));
    vm.expose("assets", assets);
}

} // namespace engine::script::detail
