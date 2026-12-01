// The Lua `ocean` table (ROADMAP R16.1): the scene's FFT ocean, through the
// same control surface as the remote ocean.* commands
// (engine/scene/ocean_api.hpp) — see docs/scripting.md.

#include <nlohmann/json.hpp>

#include "engine/scene/ocean_api.hpp"
#include "engine/scene/scene.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

void register_ocean(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State*  L = vm.state();
    sol::table  t(L, sol::create);
    t.set("get", bind(L, [ctx](sol::this_state s) -> Result<sol::object> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              return json_to_lua(s.lua_state(), scene::ocean_report(**r.value));
          }));
    t.set("set", bind(L, [ctx](const sol::table& spec, sol::this_state s) -> Result<sol::object> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              auto json = lua_to_json(spec, true);
              if (!json.value) return fail("ocean.set: " + json.value.error().message);
              if (auto ok = scene::set_ocean(*ctx->scene, *json.value); !ok) {
                  return fail("ocean.set: " + ok.error().message);
              }
              return json_to_lua(s.lua_state(), scene::ocean_report(**r.value));
          }));
    // ocean.height(x, z): the water's world y there (what buoyancy floats on).
    t.set("height", bind(L, [ctx](double x, double z) -> Result<double> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              auto out = scene::ocean_heights(*ctx->scene, nlohmann::json{{"x", x}, {"z", z}});
              if (!out) return fail("ocean.height: " + out.error().message);
              return (*out)["height"].get<double>();
          }));
    vm.expose("ocean", t);
}

} // namespace engine::script::detail
