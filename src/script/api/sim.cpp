// The Lua `sim` and `units` tables (ROADMAP G21.0, docs/design/rts.md §10.3):
// the deterministic simulation, through the same control surface as the
// remote sim.* / units.* methods (engine/scene/sim_api.hpp) — see
// docs/scripting.md. Scripts read the sim and change it only through
// commands (units.spawn submits one), so a script's own floats, timing and
// randomness never reach the simulation.

#include <nlohmann/json.hpp>

#include "engine/core/path_confine.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/sim_api.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

namespace {

using ApiFn = scene::SimApiResult (*)(entt::registry&, const nlohmann::json&);

// fn(spec?) -> the report as a Lua table; failures raise a Lua error.
Result<sol::object> call(ApiContext& ctx, lua_State* L, ApiFn fn, const sol::object& spec) {
    auto r = scene_registry(ctx);
    if (!r.value) return std::unexpected(r.value.error());
    nlohmann::json params = nlohmann::json::object();
    if (spec.valid() && spec.get_type() != sol::type::lua_nil) {
        auto json = lua_to_json(spec, true);
        if (!json.value) return fail(json.value.error().message);
        params = std::move(*json.value);
    }
    auto out = fn(**r.value, params);
    if (!out) return fail(out.error().message);
    return json_to_lua(L, *out);
}

scene::SimPathResolver resolver(const ApiContext& ctx) {
    if (ctx.services.project_root.empty()) return {};
    return [root = ctx.services.project_root](std::string_view relative) {
        return core::confine_to_root(root, relative);
    };
}

scene::SimApiResult record(entt::registry& r, const nlohmann::json& p, const ApiContext& ctx) {
    return scene::sim_record(r, p, resolver(ctx));
}

scene::SimApiResult replay(entt::registry& r, const nlohmann::json& p, const ApiContext& ctx) {
    return scene::sim_replay(r, p, resolver(ctx));
}

} // namespace

void register_sim(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State*  L = vm.state();

    sol::table sim(L, sol::create);
    sim.set("status", bind(L, [ctx](sol::this_state s) { return call(*ctx, s.lua_state(), scene::sim_status, sol::lua_nil); }));
    sim.set("tick", bind(L, [ctx](sol::this_state s) -> Result<sol::object> {
                auto status = call(*ctx, s.lua_state(), scene::sim_status, sol::lua_nil);
                if (!status.value) return std::unexpected(status.value.error());
                return sol::object(status.value->as<sol::table>()["tick"]);
            }));
    // sim.step(ticks?)
    sim.set("step", bind(L, [ctx](sol::object ticks, sol::this_state s) -> Result<sol::object> {
                auto r = scene_registry(*ctx);
                if (!r.value) return std::unexpected(r.value.error());
                nlohmann::json params = nlohmann::json::object();
                if (ticks.is<lua_Integer>()) params["ticks"] = ticks.as<lua_Integer>();
                else if (ticks.valid() && ticks.get_type() != sol::type::lua_nil) {
                    return fail("sim.step: expected a number of ticks");
                }
                auto out = scene::sim_step(**r.value, params);
                if (!out) return fail(out.error().message);
                return json_to_lua(s.lua_state(), *out);
            }));
    sim.set("pause", bind(L, [ctx](bool paused, sol::this_state s) -> Result<sol::object> {
                auto r = scene_registry(*ctx);
                if (!r.value) return std::unexpected(r.value.error());
                auto out = scene::sim_pause(**r.value, {{"paused", paused}});
                if (!out) return fail(out.error().message);
                return json_to_lua(s.lua_state(), *out);
            }));
    sim.set("speed", bind(L, [ctx](double factor, sol::this_state s) -> Result<sol::object> {
                auto r = scene_registry(*ctx);
                if (!r.value) return std::unexpected(r.value.error());
                auto out = scene::sim_speed(**r.value, {{"factor", factor}});
                if (!out) return fail(out.error().message);
                return json_to_lua(s.lua_state(), *out);
            }));
    // sim.hash{tick = n} / sim.hash{range = {a, b}} / sim.hash()
    sim.set("hash", bind(L, [ctx](sol::object spec, sol::this_state s) { return call(*ctx, s.lua_state(), scene::sim_hash, spec); }));
    sim.set("record", bind(L, [ctx](sol::object spec, sol::this_state s) -> Result<sol::object> {
                auto r = scene_registry(*ctx);
                if (!r.value) return std::unexpected(r.value.error());
                auto json = lua_to_json(spec, true);
                if (!json.value) return fail("sim.record: " + json.value.error().message);
                auto out = record(**r.value, *json.value, *ctx);
                if (!out) return fail(out.error().message);
                return json_to_lua(s.lua_state(), *out);
            }));
    sim.set("replay", bind(L, [ctx](sol::object spec, sol::this_state s) -> Result<sol::object> {
                auto r = scene_registry(*ctx);
                if (!r.value) return std::unexpected(r.value.error());
                auto json = lua_to_json(spec, true);
                if (!json.value) return fail("sim.replay: " + json.value.error().message);
                auto out = replay(**r.value, *json.value, *ctx);
                if (!out) return fail(out.error().message);
                return json_to_lua(s.lua_state(), *out);
            }));
    vm.expose("sim", sim);

    sol::table units(L, sol::create);
    units.set("spawn", bind(L, [ctx](sol::object spec, sol::this_state s) { return call(*ctx, s.lua_state(), scene::units_spawn, spec); }));
    units.set("query", bind(L, [ctx](sol::object spec, sol::this_state s) { return call(*ctx, s.lua_state(), scene::units_query, spec); }));
    vm.expose("units", units);
}

} // namespace engine::script::detail
