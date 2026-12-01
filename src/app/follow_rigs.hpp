#pragma once

// Follow rigs (G15.2) in the application's world: follow_rig_system with
// collision against the simulated physics world, the scripts' on_camera
// hook and the G5 actions. WorldRuntime runs it in the scene tick's
// pre_render hook: after physics, character movement, scripts and the
// transform pass, before render collection, so the camera never lags the
// player by a frame.

#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>

namespace engine::input {
class Actions;
}
namespace engine::physics {
class PhysicsWorld;
}
namespace engine::script {
class ScriptRuntime;
}

namespace quat::app {

// `physics` (may be null: no collision), `scripts` (may be null or stopped:
// no hook), `actions` (null: no rig input, e.g. while the editor's fly
// camera has the view). `dt` is the frame's real time.
void update_follow_rigs(entt::registry& registry, const engine::physics::PhysicsWorld* physics,
                        engine::script::ScriptRuntime* scripts, const engine::input::Actions* actions,
                        float dt);

// Takes every rig's cut flag (FollowRigState::cut, set by a snap: the first
// frame, a teleported target, remote `immediate`) and returns true when the
// rig on `view_camera` (the camera the frame renders through; entt::null when
// the editor's fly camera has the view) cut: the frame then restarts temporal
// history (TAA, R11) instead of blending across the jump.
[[nodiscard]] bool take_follow_cut(entt::registry& registry, entt::entity view_camera);

} // namespace quat::app
