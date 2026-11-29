// The weather for scripts (ROADMAP R13.2; docs/scripting.md "Weather"):
//   weather.get()                  the weather (fields, present, transition)
//   weather.set(fields[, seconds]) merge fields; with seconds, ease there
//                                  (the roadmap's Lua set_weather)
//   weather.strike([options])      a lightning strike next frame:
//                                  {seed, bearing = {x, z}, distance_m}
// The same surface as the remote weather.* commands (engine/scene/weather_api.hpp).

#include <cmath>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/weather_api.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

namespace {

// weather.strike's options table, checked field by field.
[[nodiscard]] Result<scene::LightningRequest> strike_options(const sol::object& options) {
    scene::LightningRequest req;
    req.seed = scene::fresh_lightning_seed(); // without one: a new bolt each call
    if (!options.valid() || options.get_type() == sol::type::lua_nil) return req;
    if (options.get_type() != sol::type::table) return fail("strike: expected an options table");
    const sol::table t = options.as<sol::table>();
    for (const auto& [key, value] : t) {
        if (key.get_type() != sol::type::string) return fail("strike: option names are strings");
        const std::string name = key.as<std::string>();
        if (name == "seed") {
            if (value.get_type() != sol::type::number) return fail("strike: seed must be a number");
            const double s = value.as<double>();
            if (!std::isfinite(s) || std::floor(s) != s || s < 0.0 || s > 4294967295.0) {
                return fail("strike: seed must be a whole number in [0, 4294967295]");
            }
            req.seed = static_cast<std::uint32_t>(s);
        } else if (name == "distance_m") {
            if (value.get_type() != sol::type::number) return fail("strike: distance_m must be a number");
            const double d = value.as<double>();
            if (!std::isfinite(d) || d < 0.0 || d > 4000.0) return fail("strike: distance_m in [0, 4000]");
            req.distance_m = static_cast<float>(d);
        } else if (name == "bearing") {
            if (value.get_type() != sol::type::table) return fail("strike: bearing must be {x, z}");
            const sol::table b = value.as<sol::table>();
            const sol::object x = b[1];
            const sol::object z = b[2];
            if (x.get_type() != sol::type::number || z.get_type() != sol::type::number) {
                return fail("strike: bearing must be {x, z}");
            }
            const glm::vec2 dir(x.as<float>(), z.as<float>());
            if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || glm::length(dir) < 1e-6F) {
                return fail("strike: bearing must be a non-zero direction");
            }
            req.bearing = glm::normalize(dir);
        } else {
            return fail("strike: unknown option '" + name + "' (seed, bearing, distance_m)");
        }
    }
    return req;
}

} // namespace

void register_weather(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State* L = vm.state();
    sol::table t(L, sol::create);
    t.set("get", bind(L, [ctx](sol::this_state s) -> Result<sol::object> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              return json_to_lua(s.lua_state(), scene::weather_report(**r.value));
          }));
    t.set("set", bind(L, [ctx](const sol::table& fields, sol::optional<double> seconds,
                               sol::this_state s) -> Result<sol::object> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              auto json = lua_to_json(fields, true);
              if (!json.value) return fail("set: " + json.value.error().message);
              if (seconds) (*json.value)["transition_s"] = *seconds;
              if (auto ok = scene::set_weather(*ctx->scene, *json.value); !ok) {
                  return fail("set: " + ok.error().message);
              }
              return json_to_lua(s.lua_state(), scene::weather_report(**r.value));
          }));
    t.set("strike", bind(L, [ctx](sol::object options) -> Result<void> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              auto req = strike_options(options);
              if (!req.value) return std::unexpected(req.value.error());
              scene::request_lightning(**r.value, *req.value);
              return {};
          }));
    vm.expose("weather", t);
}

} // namespace engine::script::detail
