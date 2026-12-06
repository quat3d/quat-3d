// The Lua `rts` table (ROADMAP G21.0b, docs/design/rts.md §12): rts.map.bake
// and rts.map.status, through the same control surface as the remote
// rts.map.* methods (engine/scene/rts_map_api.hpp) — see docs/scripting.md.

#include <nlohmann/json.hpp>

#include "engine/scene/rts_map_api.hpp"
#include "engine/scene/rts_map_job.hpp"
#include "engine/scene/scene.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

namespace {

using MapFn = scene::SimApiResult (*)(entt::registry&, const nlohmann::json&, const std::filesystem::path&,
                                      const scene::RtsMapTerrainProvider&);

// fn(spec) -> the report as a Lua table; failures raise a Lua error.
Result<sol::object> call(ApiContext& ctx, lua_State* L, MapFn fn, const sol::object& spec, const char* name) {
    auto r = scene_registry(ctx);
    if (!r.value) return std::unexpected(r.value.error());
    nlohmann::json params = nlohmann::json::object();
    if (spec.valid() && spec.get_type() != sol::type::lua_nil) {
        auto json = lua_to_json(spec, true);
        if (!json.value) return fail(std::string(name) + ": " + json.value.error().message);
        params = std::move(*json.value);
    }
    auto out = fn(**r.value, params, ctx.services.project_root, ctx.services.rts_map_terrain);
    if (!out) return fail(out.error().message);
    return json_to_lua(L, *out);
}

} // namespace

void register_rts(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State* L = vm.state();

    sol::table map(L, sol::create);
    // rts.map.bake{path = "maps/skirmish.rtsmap", size = {1024, 1024}, ...}
    map.set("bake", bind(L, [ctx](sol::object spec, sol::this_state s) {
                return call(*ctx, s.lua_state(), scene::rts_map_bake, spec, "rts.map.bake");
            }));
    // rts.map.status{path = "maps/skirmish.rtsmap"}
    map.set("status", bind(L, [ctx](sol::object spec, sol::this_state s) {
                return call(*ctx, s.lua_state(), scene::rts_map_status, spec, "rts.map.status");
            }));

    // rts.map.job{id, cancel?}: the async bake's progress (see rts.map.bake{async = true})
    map.set("job", bind(L, [ctx](sol::object spec, sol::this_state s) -> Result<sol::object> {
                auto r = scene_registry(*ctx);
                if (!r.value) return std::unexpected(r.value.error());
                nlohmann::json params = nlohmann::json::object();
                if (spec.valid() && spec.get_type() != sol::type::lua_nil) {
                    auto json = lua_to_json(spec, true);
                    if (!json.value) return fail("rts.map.job: " + json.value.error().message);
                    params = std::move(*json.value);
                }
                auto out = scene::rts_map_job(**r.value, params);
                if (!out) return fail(out.error().message);
                return json_to_lua(s.lua_state(), *out);
            }));

    sol::table rts(L, sol::create);
    rts.set("map", map);
    vm.expose("rts", rts);
}

} // namespace engine::script::detail
