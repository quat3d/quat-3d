// The `scatter` table scripts use (ROADMAP R9.5) — see docs/scripting.md
// ("Scatter"). Paints and undoes ScatterBrush strokes; the Scatter,
// ScatterMasks and ScatterBrush components themselves are edited through the
// codec (entity:set("scatter", {...})). Parameter checks are the remote
// API's (scene::read_stroke_options).

#include <cmath>
#include <string>

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scatter.hpp"
#include "lua_vm.hpp"
#include "script_api.hpp"

namespace engine::script::detail {

void register_scatter(LuaVm& vm, ApiContext& c) {
    lua_State* L = vm.state();
    ApiContext* ctx = &c;
    sol::table t(L, sol::create);

    // scatter.stroke(e, centre (vec3, world; y ignored), {op, radius, density,
    // strength, seed}) -> the stroke's seed. Adds a scatter_brush when the
    // entity has none; placements regenerate next frame.
    t.set("stroke", bind(L, [ctx](const ScriptEntity& e, const glm::vec3& centre,
                                  sol::optional<sol::table> opts) -> Result<std::uint32_t> {
              auto r = live_entity(*ctx, e);
              if (!r.value) return std::unexpected(r.value.error());
              entt::registry& reg = **r.value;
              nlohmann::json params = nlohmann::json::object();
              if (opts) {
                  auto j = lua_to_json(sol::object(*opts), true);
                  if (!j.value) return std::unexpected(j.value.error());
                  params = std::move(*j.value);
              }
              core::JsonFields f(params, "scatter.stroke");
              scene::ScatterStroke stroke;
              bool has_seed = false;
              scene::read_stroke_options(f, stroke, has_seed);
              if (auto ok = f.finish(); !ok) return fail(ok.error().message);
              if (!(std::abs(centre.x) <= 1.0e6F) || !(std::abs(centre.z) <= 1.0e6F)) {
                  return fail("scatter.stroke: centre must be finite and within 1e6");
              }
              auto& brush = reg.get_or_emplace<scene::ScatterBrush>(e.id);
              if (brush.strokes.size() >= scene::k_scatter_max_strokes) {
                  return fail("scatter.stroke: the brush of " + describe_entity(reg, e.id) + " is full");
              }
              if (!has_seed) stroke.seed = scene::next_stroke_seed(brush);
              const auto* tr = reg.try_get<scene::Transform>(e.id);
              const glm::vec3 origin = tr != nullptr ? glm::vec3(tr->world[3]) : glm::vec3(0.0F);
              stroke.centre = glm::vec2(centre.x - origin.x, centre.z - origin.z);
              brush.strokes.push_back(stroke);
              return stroke.seed;
          }));

    // scatter.undo(e, count = 1) -> strokes removed.
    t.set("undo", bind(L, [ctx](const ScriptEntity& e, sol::optional<int> count) -> Result<int> {
              auto r = live_entity(*ctx, e);
              if (!r.value) return std::unexpected(r.value.error());
              auto* brush = (*r.value)->try_get<scene::ScatterBrush>(e.id);
              if (brush == nullptr) return 0;
              const int n = count.value_or(1);
              if (n < 1) return fail("scatter.undo: count must be >= 1");
              return static_cast<int>(scene::undo_strokes(*brush, static_cast<std::size_t>(n)));
          }));

    // scatter.info(e) -> {instances, strokes, generation, warning?} or nil.
    t.set("info", bind(L, [ctx](const ScriptEntity& e, sol::this_state s) -> Result<sol::object> {
              auto r = live_entity(*ctx, e);
              if (!r.value) return std::unexpected(r.value.error());
              const entt::registry& reg = **r.value;
              const auto* sc = reg.try_get<scene::Scatter>(e.id);
              const auto* brush = reg.try_get<scene::ScatterBrush>(e.id);
              if (sc == nullptr && brush == nullptr) return sol::make_object(s.lua_state(), sol::lua_nil);
              const auto* mesh = reg.try_get<scene::InstancedMesh>(e.id);
              const auto* status = reg.try_get<scene::ScatterStatus>(e.id);
              sol::table out(s.lua_state(), sol::create);
              out["instances"] = mesh != nullptr ? mesh->instances.size() : 0U;
              out["strokes"] = brush != nullptr ? brush->strokes.size() : 0U;
              out["generation"] = sc != nullptr ? sc->generation : brush->generation;
              if (status != nullptr && !status->warning.empty()) out["warning"] = status->warning;
              return sol::object(out);
          }));

    vm.expose("scatter", t);
}

} // namespace engine::script::detail
