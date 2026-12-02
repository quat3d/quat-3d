// The Lua `camera` table (G15.2): the game camera (camera.active /
// camera.set_active, through scene::set_active_camera like the editor and
// remote camera.active.set), and the CameraPose a follow rig's on_camera hook
// edits — see docs/scripting.md ("Cameras").

#include <cmath>

#include <entt/entity/registry.hpp>

#include "engine/scene/follow_rig.hpp"
#include "engine/scene/scene.hpp"
#include "script/lua_vm.hpp"
#include "script/script_api.hpp"

namespace engine::script::detail {

namespace {

using scene::FollowPose;

// A finite number, or the field keeps its value (resolve clamps the rest).
void set_finite(float& field, float v) {
    if (std::isfinite(v)) field = v;
}

void bind_pose(sol::state_view lua) {
    sol::automagic_enrollments none;
    none.default_constructor = false;
    none.pairs_operator = false;
    none.to_string_operator = false;
    none.call_operator = false;
    none.less_than_operator = false;
    none.less_than_or_equal_to_operator = false;
    none.length_operator = false;
    none.equal_to_operator = false;
    auto t = lua.new_usertype<FollowPose>("CameraPose", none);
    t.set("pivot", sol::property([](const FollowPose& p) { return p.pivot; },
                                 [](FollowPose& p, const glm::vec3& v) {
                                     if (std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)) p.pivot = v;
                                 }));
    t.set("yaw", sol::property([](const FollowPose& p) { return p.yaw_deg; },
                               [](FollowPose& p, float v) { set_finite(p.yaw_deg, v); }));
    t.set("pitch", sol::property([](const FollowPose& p) { return p.pitch_deg; },
                                 [](FollowPose& p, float v) { set_finite(p.pitch_deg, v); }));
    t.set("distance", sol::property([](const FollowPose& p) { return p.distance; },
                                    [](FollowPose& p, float v) { set_finite(p.distance, v); }));
    t.set("shoulder", sol::property([](const FollowPose& p) { return p.shoulder; },
                                    [](FollowPose& p, float v) { set_finite(p.shoulder, v); }));
    t.set("look_height", sol::property([](const FollowPose& p) { return p.look_height; },
                                       [](FollowPose& p, float v) { set_finite(p.look_height, v); }));
}

} // namespace

void register_camera(LuaVm& vm, ApiContext& c) {
    ApiContext* ctx = &c;
    lua_State* L = vm.state();
    bind_pose(vm.lua());
    sol::table t(L, sol::create);
    t.set("active", bind(L, [ctx](sol::this_state s) -> Result<sol::object> {
              auto r = scene_registry(*ctx);
              if (!r.value) return std::unexpected(r.value.error());
              const entt::entity e = scene::find_active_camera(**r.value);
              if (e == entt::null) return sol::make_object(s.lua_state(), sol::lua_nil);
              return sol::make_object(s.lua_state(), ScriptEntity{e});
          }));
    t.set("set_active", bind(L, [ctx](const ScriptEntity& e) -> Result<void> {
              auto r = live_entity(*ctx, e);
              if (!r.value) return std::unexpected(r.value.error());
              if (auto ok = scene::set_active_camera(**r.value, e.id); !ok) {
                  return fail("camera.set_active: " + ok.error().message);
              }
              return {};
          }));
    vm.expose("camera", t);
}

} // namespace engine::script::detail
