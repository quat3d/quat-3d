#pragma once

// Follow rig (G15.2): the third-person camera. A `FollowRig` component on a
// camera entity follows a target entity (the player) and drives the camera's
// Transform; the `Camera` component on the same entity stays the lens. It is
// G15.1's target-space design (camera_rig.hpp) around a moving pivot:
//
//   - the pivot is the target's position plus `pivot_offset` in the target's
//     frame (over the head), plus a camera-relative `shoulder_offset` (over
//     the shoulder; negate it to swap shoulders);
//   - yaw, pitch and distance are authored targets with limits, chased by the
//     exact critically damped springs of engine/core/spring.hpp (distance on
//     a log scale), with separate half-lives for position (horizontal and
//     vertical) and rotation;
//   - look-ahead: the pivot leads the target along its horizontal velocity;
//   - collision: a chain of sphere casts, target -> pivot -> shoulder ->
//     desired eye, none of which passes a hit. A hit pulls
//     the camera in at once; when the obstruction clears it eases back out on
//     a spring (Haigh-Hutchinson, "Real-Time Cameras", 2009, ch. 7; Nesky,
//     "50 Game Camera Mistakes", GDC 2014). The cast ignores the target's own
//     colliders, and being swept it cannot step over thin obstacles.
//
// Per update: input -> springs (the rig solve) -> the per-camera hook (Lua
// `on_camera`, which may adjust the solved pose) -> collision -> Transform.
// The hook sees and edits the damped output, never the spring state, so a
// script cannot fight the springs. docs/follow-rig.md has the details.
//
// Angles follow camera_framing.hpp / camera_rig.hpp: forward = (cos p cos y,
// sin p, cos p sin y), degrees, pitch negative looking down. Yaw -90 looks
// along -Z.

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>

#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace engine::input {
class Actions;
}
namespace engine::physics {
class PhysicsWorld;
}

namespace engine::scene {

// Damped current values and the last output (system-managed; `valid` false
// until the first update, and again after a cut).
struct FollowRigState {
    bool      valid = false;
    glm::vec3 pivot{0.0F};     // damped pivot, look-ahead included, no shoulder
    glm::vec3 pivot_vel{0.0F};
    float     yaw_deg = 0.0F, yaw_vel = 0.0F;
    float     pitch_deg = 0.0F, pitch_vel = 0.0F;
    float     log_distance = 0.0F, log_distance_vel = 0.0F;
    float     shoulder = 0.0F, shoulder_vel = 0.0F;
    glm::vec3 look_ahead{0.0F}, look_ahead_vel{0.0F};
    glm::vec3 last_target{0.0F}; // the target's position at the previous update
    // Collision: the camera's distance from the pivot, while an obstruction
    // shortens it or it eases back out (`pulled_in`).
    float     collision_distance = 0.0F, collision_vel = 0.0F;
    bool      pulled_in = false;
    // The last output.
    glm::vec3 eye{0.0F};
    glm::vec3 aim{0.0F};
    float     distance = 0.0F; // eye to pivot, after collision
    bool      blocked = false;   // collision shortened the camera this update
    bool      too_close = false; // closer to the pivot than collision_min_distance (fade the target)
    // Set by every cut (follow_rig_snap); the application takes it to restart
    // temporal history (R11) when this rig drives the view.
    bool      cut = false;
};

struct FollowRig {
    // What to follow. `target_name` (a unique entity Name) is resolved when
    // `target` is not a live entity, so scene files and copies refer by name.
    entt::entity target = entt::null;
    std::string  target_name;
    // Framing.
    glm::vec3 pivot_offset{0.0F, 1.5F, 0.0F}; // in the target's frame (rotation only), metres
    float     shoulder_offset = 0.0F;         // camera right (negative: left shoulder), metres
    float     look_height = 0.0F;             // aim this far above the pivot, metres
    // Targets (authored; input, scripts and remote calls move them).
    float yaw_deg = -90.0F;
    float pitch_deg = -15.0F;
    float distance = 5.0F;
    // Limits.
    float min_distance = 1.0F;
    float max_distance = 12.0F;
    float min_pitch_deg = -70.0F;
    float max_pitch_deg = 50.0F;
    // Smoothing (exact critically damped springs; 0 = rigid).
    float position_halflife_s = 0.08F; // the pivot, horizontally
    float vertical_halflife_s = 0.15F; // the pivot, vertically (jumps bob less)
    float rotation_halflife_s = 0.05F; // yaw and pitch
    float zoom_halflife_s = 0.12F;     // distance (log scale)
    float shoulder_halflife_s = 0.15F; // shoulder offset (a swap glides)
    // Look-ahead: the pivot leads the target by its horizontal velocity times
    // `look_ahead_s`, at most `look_ahead_max` metres.
    float look_ahead_s = 0.0F;
    float look_ahead_max = 2.0F;
    float look_ahead_halflife_s = 0.3F;
    // A target that moves farther than this in one update was teleported
    // (a respawn): the rig cuts to it instead of gliding.
    float snap_distance = 10.0F;
    // Collision.
    bool  collision = true;
    float collision_radius = 0.25F;      // the swept sphere (cover the near plane)
    // Closer to the pivot than this, current.too_close is set so the game can
    // fade or hide the target. The camera itself never goes past a hit.
    float collision_min_distance = 0.3F;
    float collision_ease_out_halflife_s = 0.3F;
    // Keep the Camera lens (R20 depth of field) focused on the aim point.
    bool focus_lens = true;
    FollowRigState state;
};

// Optional: G5 actions that drive the rig, by name (empty = unused). Rates
// are per second (sticks, keys); deltas per frame (mouse).
struct FollowRigInput {
    std::string orbit;        // axis1d rate: positive turns right
    std::string pitch;        // axis1d rate: positive looks up
    std::string orbit_delta;  // axis1d delta (mouse:delta_x, e.g. with mouse:right)
    std::string pitch_delta;  // axis1d delta (mouse:delta_y: y down looks down)
    std::string zoom;         // axis1d delta: wheel steps, positive zooms in
    float orbit_speed_deg = 150.0F; // degrees per second at full rate
    float pitch_speed_deg = 100.0F;
    float orbit_delta_deg = 0.2F;   // degrees per unit of orbit_delta / pitch_delta
    bool  invert_pitch = false;
    float zoom_step = 1.15F;        // distance factor per wheel step
};

// The solved (damped) pose the per-camera hook sees and may edit.
struct FollowPose {
    glm::vec3 pivot{0.0F}; // world, look-ahead included, before the shoulder offset
    float     yaw_deg = 0.0F;
    float     pitch_deg = 0.0F;
    float     distance = 1.0F;
    float     shoulder = 0.0F;
    float     look_height = 0.0F;
};

// The target as the rig reads it: position and rotation of its world matrix
// (scale removed).
struct FollowTarget {
    glm::vec3 position{0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
};
[[nodiscard]] FollowTarget follow_target_of(const glm::mat4& world);

// Where the camera ends up: eye, the point it looks at, and its distance
// from the (shouldered) pivot.
struct FollowView {
    glm::vec3 eye{0.0F};
    glm::vec3 aim{0.0F, 0.0F, -1.0F};
    float     distance = 0.0F;
    bool      blocked = false;
    bool      too_close = false;
};

// ---- Pure steps (tested directly) ---------------------------------------------

// The undamped pivot: target position + pivot_offset rotated by the target.
[[nodiscard]] glm::vec3 follow_pivot_goal(const FollowRig& rig, const FollowTarget& target);
// Clamps the targets into the limits.
void follow_rig_clamp(FollowRig& rig);
// Snaps the damped state to the targets around `target` (first update, cuts,
// remote `immediate`).
void follow_rig_snap(FollowRig& rig, const FollowTarget& target);
// Advances the springs and the look-ahead by `dt` toward `target` (snaps
// first when the state is invalid or the target jumped past snap_distance).
void follow_rig_step(FollowRig& rig, const FollowTarget& target, float dt);
// The damped pose of the current state.
[[nodiscard]] FollowPose follow_rig_pose(const FollowRig& rig);
// Applies FollowRigInput's actions to the rig's targets.
void follow_rig_apply_input(FollowRig& rig, const FollowRigInput& in, const input::Actions& actions,
                            float dt);

// A swept-sphere query: how far a sphere of `radius` travels from `from`
// toward `to` before it touches something (0 when it starts inside), or
// nullopt when the path is clear.
using FollowCastFn =
    std::function<std::optional<float>(const glm::vec3& from, const glm::vec3& to, float radius)>;

// Collision and placement for `pose` (after the hook), as a chain of swept
// spheres: from `anchor` (the undamped point on the target,
// follow_pivot_goal) to the pivot, from the pivot to the shoulder, then from
// the shouldered pivot back to the desired distance. No link passes a hit, so
// whatever the springs, look-ahead or hook did to the pose, the camera stays
// on the target's side of every wall. A hit closer than the camera pulls it
// in at once; once the hit moves away (or clears), the camera eases back out
// with collision_ease_out_halflife_s. Without an obstruction the camera keeps
// the pose's distance exactly. Updates the rig's collision state and last
// output. Without `cast` (or with collision off) the camera eases out to the
// full distance.
[[nodiscard]] FollowView follow_rig_resolve(FollowRig& rig, const glm::vec3& anchor, const FollowPose& pose,
                                            const FollowCastFn& cast, float dt);

// The camera-to-world matrix looking from view.eye at view.aim.
[[nodiscard]] glm::mat4 follow_view_matrix(const FollowView& view);

// The live target entity: `target` when valid, else the unique entity named
// `target_name` (cached into `target`); entt::null when there is none.
[[nodiscard]] entt::entity follow_rig_target(const entt::registry& registry, FollowRig& rig);

// ---- System -------------------------------------------------------------------

// The most entities a rig's cast ignores: the camera and the target's
// hierarchy, breadth-first. Deeper descendants are not ignored, so their
// colliders can block the camera.
inline constexpr std::size_t follow_max_ignored = 256;

struct FollowEnvironment {
    // G5 actions for FollowRigInput (null: no input this update).
    const input::Actions* actions = nullptr;
    // Swept-sphere query against the world, skipping bodies owned by the
    // `ignore` entities (the camera and the target's hierarchy; at most
    // follow_max_ignored). Empty: no collision.
    std::function<std::optional<float>(const glm::vec3& from, const glm::vec3& to, float radius,
                                       std::span<const entt::entity> ignore)>
        cast;
    // Per-camera hook run between the solve and collision (Lua on_camera);
    // it edits `pose` in place.
    std::function<void(entt::entity camera, float dt, FollowPose& pose)> hook;
};

// Runs after physics, character movement and the transform pass, before
// rendering (WorldRuntime's pre_render hook), so the camera sees the target
// where this frame draws it. `dt` is real time: the camera settles and orbits
// while the simulation is paused. Writes each rig entity's world transform
// (and its children's).
void follow_rig_system(entt::registry& registry, float dt, const FollowEnvironment& env);

// FollowEnvironment::cast over a physics world: a sphere cast against static
// and dynamic bodies (characters and triggers do not block the camera).
[[nodiscard]] std::function<std::optional<float>(const glm::vec3& from, const glm::vec3& to, float radius,
                                                 std::span<const entt::entity> ignore)>
follow_physics_cast(const physics::PhysicsWorld& world);

} // namespace engine::scene
