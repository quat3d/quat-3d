// The Lua `decals` table (ROADMAP R24.1): place, edit, remove and find
// deferred decals through the same control surface as the remote decal.*
// methods (engine/scene/decal_api.hpp) — see docs/scripting.md ("Decals").

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/decal.hpp"
#include "engine/scene/decal_api.hpp"
#include "engine/scene/scene.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

namespace {

// decal_report plus `entity` (an Entity handle).
[[nodiscard]] sol::object report_object(lua_State* L, const entt::registry& r, entt::entity e) {
    sol::table t = json_to_lua(L, scene::decal_report(r, e)).as<sol::table>();
    t["entity"] = ScriptEntity{e};
    return t;
}

// A decal entity of the live scene.
[[nodiscard]] Result<entt::registry*> decal_of(ApiContext& ctx, const ScriptEntity& e,
                                               const char* what) {
    auto r = live_entity(ctx, e);
    if (!r.value) return std::unexpected(r.value.error());
    if (!(*r.value)->all_of<scene::Decal>(e.id)) {
        return fail(std::string(what) + ": " + describe_entity(**r.value, e.id) + " has no decal");
    }
    return *r.value;
}

} // namespace

// The roots a texture path is checked against, as for decal.place over MCP:
// a typo is reported to the script, not left to a decal that never draws.
[[nodiscard]] static scene::DecalTextureRoots texture_roots(const ApiContext& c) {
    return {c.services.project_root, c.services.engine_root};
}

void register_decals(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State*  L = vm.state();
    sol::table  t(L, sol::create);
    // decals.place{position = {x, y, z}, normal = ..., size = {w, h}, ...}: a new decal entity.
    t.set("place", bind(L, [ctx](const sol::table& spec) -> Result<ScriptEntity> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              auto json = lua_to_json(spec, true);
              if (!json.value) return fail("decals.place: " + json.value.error().message);
              auto e = scene::place_decal(*ctx->scene, *json.value, texture_roots(*ctx));
              if (!e) return fail("decals.place: " + e.error().message);
              return ScriptEntity{*e};
          }));
    // decals.edit(entity, {...}): placement or decal fields; all or nothing.
    t.set("edit", bind(L, [ctx](const ScriptEntity& e, const sol::table& spec,
                                sol::this_state s) -> Result<sol::object> {
              auto r = decal_of(*ctx, e, "decals.edit");
              if (!r.value) return std::unexpected(r.value.error());
              auto json = lua_to_json(spec, true);
              if (!json.value) return fail("decals.edit: " + json.value.error().message);
              if (auto ok = scene::edit_decal(*ctx->scene, e.id, *json.value, texture_roots(*ctx)); !ok) {
                  return fail("decals.edit: " + ok.error().message);
              }
              return report_object(s.lua_state(), **r.value, e.id);
          }));
    // decals.get(entity): its report (placement and decal fields).
    t.set("get", bind(L, [ctx](const ScriptEntity& e, sol::this_state s) -> Result<sol::object> {
              auto r = decal_of(*ctx, e, "decals.get");
              if (!r.value) return std::unexpected(r.value.error());
              return report_object(s.lua_state(), **r.value, e.id);
          }));
    // decals.remove(entity): removes the decal component (the entity stays).
    t.set("remove", bind(L, [ctx](const ScriptEntity& e) -> Result<bool> {
              auto r = decal_of(*ctx, e, "decals.remove");
              if (!r.value) return std::unexpected(r.value.error());
              return scene::remove_component(**r.value, e.id, "decal");
          }));
    // decals.query{at = {x, y, z}} / {near = ..., radius = m} / {}: reports in draw order.
    t.set("query", bind(L, [ctx](sol::optional<sol::table> filter,
                                 sol::this_state s) -> Result<sol::object> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              nlohmann::json params = nlohmann::json::object();
              if (filter) {
                  auto json = lua_to_json(*filter, true);
                  if (!json.value) return fail("decals.query: " + json.value.error().message);
                  params = std::move(*json.value);
              }
              auto found = scene::query_decals(**r.value, params);
              if (!found) return fail("decals.query: " + found.error().message);
              sol::table out(s.lua_state(), sol::create);
              int i = 1;
              for (const entt::entity e : *found) out[i++] = report_object(s.lua_state(), **r.value, e);
              return sol::object(out);
          }));
    vm.expose("decals", t);
}

} // namespace engine::script::detail
