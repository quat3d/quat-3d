// The Lua `prefabs` table (ROADMAP E3.1, docs/design/prefabs.md §8): prefabs.read and
// prefabs.create_variant, through the same JSON surface as the remote prefab.read /
// prefab.create_variant methods (engine/prefab/prefab_api.hpp) — see docs/scripting.md.

#include <nlohmann/json.hpp>

#include "engine/prefab/prefab_api.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

namespace {

using ProjectApi = std::expected<nlohmann::json, asset_db::ApiError> (*)(const std::filesystem::path&, const nlohmann::json&);

// fn(spec) -> the answer as a Lua table; failures raise a Lua error naming the call.
Result<sol::object> call(ApiContext& ctx, lua_State* L, ProjectApi api, const sol::object& spec, const char* name) {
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

void register_prefabs(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State*  L = vm.state();
    sol::table  prefabs(L, sol::create);
    // prefabs.read{prefab = "assets/units/rifleman.prefab.json", resolved = false}
    prefabs.set("read", bind(L, [ctx](sol::object spec, sol::this_state s) {
                    return call(*ctx, s.lua_state(), prefab::prefab_read_call, spec, "prefabs.read");
                }));
    // prefabs.create_variant{base = "assets/units/rifleman.prefab.json", path = "assets/units/vet.prefab.json", overrides = {...}}
    // Writes a project file: a project folder only (not a packaged player, where the project is read-only).
    prefabs.set("create_variant", bind(L, [ctx](sol::object spec, sol::this_state s) {
                    return call(*ctx, s.lua_state(), prefab::prefab_create_variant_call, spec, "prefabs.create_variant");
                }));
    vm.expose("prefabs", prefabs);
}

} // namespace engine::script::detail
