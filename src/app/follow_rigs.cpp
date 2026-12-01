#include "app/follow_rigs.hpp"

#include <entt/entity/registry.hpp>

#include "engine/core/profile.hpp"
#include "engine/physics/physics_world.hpp"
#include "engine/scene/follow_rig.hpp"
#include "engine/script/script_runtime.hpp"

namespace quat::app {

void update_follow_rigs(entt::registry& registry, const engine::physics::PhysicsWorld* physics,
                        engine::script::ScriptRuntime* scripts, const engine::input::Actions* actions,
                        float dt) {
    if (registry.view<engine::scene::FollowRig>().empty()) return;
    QUAT_ZONE_C("follow_rig_system", engine::core::ProfileCategory::system);
    engine::scene::FollowEnvironment env;
    env.actions = actions;
    if (physics != nullptr) env.cast = engine::scene::follow_physics_cast(*physics);
    if (scripts != nullptr && scripts->running()) {
        env.hook = [scripts](entt::entity camera, float hook_dt, engine::scene::FollowPose& pose) {
            (void)scripts->camera_hook(camera, hook_dt, pose);
        };
    }
    engine::scene::follow_rig_system(registry, dt, env);
}

bool take_follow_cut(entt::registry& registry, entt::entity view_camera) {
    bool cut = false;
    for (auto [e, rig] : registry.view<engine::scene::FollowRig>().each()) {
        if (rig.state.cut && e == view_camera) cut = true;
        rig.state.cut = false;
    }
    return cut;
}

} // namespace quat::app
