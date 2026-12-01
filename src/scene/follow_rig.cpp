// Follow rig maths (G15.2): target, springs, look-ahead and collision — see
// include/engine/scene/follow_rig.hpp and docs/follow-rig.md.

#include "engine/scene/follow_rig.hpp"

#include <algorithm>
#include <cmath>

#include "engine/core/spring.hpp"
#include "engine/scene/camera_rig.hpp"

namespace engine::scene {

namespace {

constexpr float k_min_distance = 0.01F;
constexpr float k_up_eps = 1.0e-6F;

[[nodiscard]] glm::vec3 right_of(float yaw_deg) {
    const float y = glm::radians(yaw_deg);
    return {-std::sin(y), 0.0F, std::cos(y)};
}

[[nodiscard]] bool finite(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// The goal of the look-ahead offset for a target velocity: horizontal, scaled
// by look_ahead_s, clamped to look_ahead_max.
[[nodiscard]] glm::vec3 look_ahead_goal(const FollowRig& rig, const glm::vec3& velocity) {
    if (!(rig.look_ahead_s > 0.0F) || !(rig.look_ahead_max > 0.0F)) return glm::vec3(0.0F);
    glm::vec3 lead(velocity.x, 0.0F, velocity.z);
    lead *= rig.look_ahead_s;
    const float len = glm::length(lead);
    if (!std::isfinite(len)) return glm::vec3(0.0F);
    if (len > rig.look_ahead_max) lead *= rig.look_ahead_max / len;
    return lead;
}

// The free distance along a cast, or `full` when nothing is hit.
[[nodiscard]] float free_distance(const FollowCastFn& cast, const glm::vec3& from, const glm::vec3& to,
                                  float radius, float full) {
    if (!cast || !(full > 0.0F)) return full;
    const auto hit = cast(from, to, radius);
    if (!hit || !std::isfinite(*hit)) return full;
    return std::clamp(*hit, 0.0F, full);
}

} // namespace

FollowTarget follow_target_of(const glm::mat4& world) {
    FollowTarget t;
    t.position = glm::vec3(world[3]);
    glm::mat3 basis(world);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(basis[i]);
        if (len > k_up_eps) {
            basis[i] /= len;
        } else { // a degenerate (zero-scale) axis: fall back to the world axis
            basis[i] = glm::vec3(0.0F);
            basis[i][i] = 1.0F;
        }
    }
    t.rotation = glm::normalize(glm::quat_cast(basis));
    return t;
}

glm::vec3 follow_pivot_goal(const FollowRig& rig, const FollowTarget& target) {
    return target.position + target.rotation * rig.pivot_offset;
}

void follow_rig_clamp(FollowRig& rig) {
    rig.min_distance = std::max(rig.min_distance, k_min_distance);
    rig.max_distance = std::max(rig.max_distance, rig.min_distance);
    rig.distance = std::clamp(rig.distance, rig.min_distance, rig.max_distance);
    rig.max_pitch_deg = std::max(rig.max_pitch_deg, rig.min_pitch_deg);
    rig.pitch_deg = std::clamp(rig.pitch_deg, rig.min_pitch_deg, rig.max_pitch_deg);
    rig.yaw_deg = core::wrap_degrees(rig.yaw_deg);
}

void follow_rig_snap(FollowRig& rig, const FollowTarget& target) {
    follow_rig_clamp(rig);
    FollowRigState& s = rig.state;
    s.valid = true;
    s.look_ahead = s.look_ahead_vel = glm::vec3(0.0F);
    s.pivot = follow_pivot_goal(rig, target);
    s.pivot_vel = glm::vec3(0.0F);
    s.yaw_deg = rig.yaw_deg;
    s.pitch_deg = rig.pitch_deg;
    s.yaw_vel = s.pitch_vel = 0.0F;
    s.log_distance = std::log(rig.distance);
    s.log_distance_vel = 0.0F;
    s.shoulder = rig.shoulder_offset;
    s.shoulder_vel = 0.0F;
    s.last_target = target.position;
    // A cut keeps no pull-in: the first resolve pulls in as far as needed.
    s.cut = true; // the app restarts temporal history (R11) when the view's rig cut
    s.pulled_in = false;
    s.collision_distance = rig.distance;
    s.collision_vel = 0.0F;
}

void follow_rig_step(FollowRig& rig, const FollowTarget& target, float dt) {
    FollowRigState& s = rig.state;
    if (!(dt >= 0.0F) || !std::isfinite(dt)) dt = 0.0F;
    const bool jumped = s.valid && glm::length(target.position - s.last_target) > rig.snap_distance;
    if (!s.valid || jumped || !finite(target.position)) {
        follow_rig_snap(rig, target);
        return;
    }
    follow_rig_clamp(rig);

    // Look-ahead from the target's velocity over this update. With dt = 0
    // (paused, or a second update in one frame) the lead holds still.
    if (dt > 0.0F) {
        const glm::vec3 velocity = (target.position - s.last_target) / dt;
        core::spring_damper(s.look_ahead, s.look_ahead_vel, look_ahead_goal(rig, velocity),
                            rig.look_ahead_halflife_s, dt);
    }
    s.last_target = target.position;

    // The pivot: horizontal and vertical on their own springs.
    const glm::vec3 goal = follow_pivot_goal(rig, target) + s.look_ahead;
    core::spring_damper(s.pivot.x, s.pivot_vel.x, goal.x, rig.position_halflife_s, dt);
    core::spring_damper(s.pivot.z, s.pivot_vel.z, goal.z, rig.position_halflife_s, dt);
    core::spring_damper(s.pivot.y, s.pivot_vel.y, goal.y, rig.vertical_halflife_s, dt);

    core::spring_damper_degrees(s.yaw_deg, s.yaw_vel, rig.yaw_deg, rig.rotation_halflife_s, dt);
    s.yaw_deg = core::wrap_degrees(s.yaw_deg);
    core::spring_damper(s.pitch_deg, s.pitch_vel, rig.pitch_deg, rig.rotation_halflife_s, dt);
    core::spring_damper(s.log_distance, s.log_distance_vel, std::log(rig.distance), rig.zoom_halflife_s, dt);
    core::spring_damper(s.shoulder, s.shoulder_vel, rig.shoulder_offset, rig.shoulder_halflife_s, dt);
}

FollowPose follow_rig_pose(const FollowRig& rig) {
    const FollowRigState& s = rig.state;
    FollowPose p;
    p.pivot = s.pivot;
    p.yaw_deg = s.yaw_deg;
    p.pitch_deg = s.pitch_deg;
    p.distance = std::exp(s.log_distance);
    p.shoulder = s.shoulder;
    p.look_height = rig.look_height;
    return p;
}

FollowView follow_rig_resolve(FollowRig& rig, const glm::vec3& anchor, const FollowPose& in,
                              const FollowCastFn& cast, float dt) {
    FollowRigState& s = rig.state;
    if (!(dt >= 0.0F) || !std::isfinite(dt)) dt = 0.0F;
    // The pose may come from a script: keep it finite and inside the hard
    // limits of the camera model.
    FollowPose pose = in;
    if (!finite(pose.pivot)) pose.pivot = s.pivot;
    if (!std::isfinite(pose.yaw_deg)) pose.yaw_deg = s.yaw_deg;
    pose.pitch_deg = std::isfinite(pose.pitch_deg) ? std::clamp(pose.pitch_deg, -89.0F, 89.0F) : s.pitch_deg;
    pose.distance = std::isfinite(pose.distance) ? std::max(pose.distance, k_min_distance) : rig.distance;
    if (!std::isfinite(pose.shoulder)) pose.shoulder = 0.0F;
    if (!std::isfinite(pose.look_height)) pose.look_height = 0.0F;

    const FollowCastFn* query = rig.collision && cast ? &cast : nullptr;
    const float radius = std::max(rig.collision_radius, 0.0F);

    // 0. The pivot, cast from the undamped anchor on the target. Spring lag,
    //    look-ahead or the hook can put the pivot inside or past a wall; the
    //    chain target -> pivot -> shoulder -> camera keeps every link clear
    //    (Haigh-Hutchinson 2009, ch. 7).
    if (query != nullptr && finite(anchor)) {
        const glm::vec3 reach = pose.pivot - anchor;
        const float len = glm::length(reach);
        if (len > k_up_eps) {
            const float free = free_distance(*query, anchor, pose.pivot, radius, len);
            pose.pivot = anchor + reach * (free / len);
        }
    }

    // 1. The shoulder, cast sideways from the pivot (a shoulder against a
    //    wall must not put the camera inside it).
    const glm::vec3 right = right_of(pose.yaw_deg);
    glm::vec3 shouldered = pose.pivot + right * pose.shoulder;
    if (query != nullptr && pose.shoulder != 0.0F) {
        const float side = std::abs(pose.shoulder);
        const float free = free_distance(*query, pose.pivot, shouldered, radius, side);
        shouldered = pose.pivot + right * std::copysign(free, pose.shoulder);
    }

    // 2. The camera, cast back from the shouldered pivot.
    const glm::vec3 forward = rig_forward(pose.yaw_deg, pose.pitch_deg);
    const float want = pose.distance;
    float allowed = want;
    if (query != nullptr) {
        const float free = free_distance(*query, shouldered, shouldered - forward * want, radius, want);
        // Never past the hit: a camera closer than collision_min_distance
        // stays in front of the wall and reports too_close instead.
        allowed = std::min(want, free);
    }

    // 3. Pull in at once, ease back out: a camera that lags into a wall shows
    //    its inside, one that pops out the moment the wall clears looks
    //    nervous (Haigh-Hutchinson 2009, ch. 7; Nesky 2014). The state is the
    //    camera's actual distance; only a camera recovering from a hit eases
    //    (zoom is already smoothed by its own spring, and a zoom in while
    //    pulled in never moves the camera closer than it is).
    if (!s.pulled_in) s.collision_distance = want;
    if (allowed < s.collision_distance) {
        s.collision_distance = allowed;
        s.collision_vel = 0.0F;
        s.pulled_in = true;
    } else if (s.pulled_in) {
        core::spring_damper(s.collision_distance, s.collision_vel, allowed, rig.collision_ease_out_halflife_s, dt);
        if (s.collision_distance >= allowed) { // recovered (the spring never overshoots; rounding may)
            s.collision_distance = allowed;
            s.collision_vel = 0.0F;
            s.pulled_in = allowed < want;
        }
    }
    if (s.collision_distance >= want) { // zoomed in past the obstruction, or clear
        s.collision_distance = want;
        s.collision_vel = 0.0F;
        s.pulled_in = false;
    }

    FollowView v;
    v.distance = s.collision_distance;
    v.eye = shouldered - forward * v.distance;
    v.aim = shouldered + glm::vec3(0.0F, pose.look_height, 0.0F);
    // A camera pulled onto its aim point still looks along the heading.
    if (glm::length(v.aim - v.eye) < k_min_distance) v.aim = v.eye + forward;
    v.blocked = allowed < want;
    v.too_close = v.distance < std::min(rig.collision_min_distance, want);
    s.eye = v.eye;
    s.aim = v.aim;
    s.distance = v.distance;
    s.blocked = v.blocked;
    s.too_close = v.too_close;
    return v;
}

glm::mat4 follow_view_matrix(const FollowView& view) {
    glm::vec3 dir = view.aim - view.eye;
    const float len = glm::length(dir);
    dir = len > k_up_eps ? dir / len : glm::vec3(0.0F, 0.0F, -1.0F);
    const float pitch = glm::degrees(std::asin(std::clamp(dir.y, -1.0F, 1.0F)));
    // Straight up or down, the heading is undefined: keep a stable one.
    const float yaw = std::abs(dir.x) + std::abs(dir.z) > k_up_eps ? glm::degrees(std::atan2(dir.z, dir.x)) : -90.0F;
    return rig_world_matrix(view.eye, yaw, std::clamp(pitch, -89.9F, 89.9F));
}

} // namespace engine::scene
