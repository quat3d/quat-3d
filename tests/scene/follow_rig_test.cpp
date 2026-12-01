// Follow rig (G15.2): springs and limits, look-ahead, cuts, collision
// pull-in and ease-out against a wall (analytic and through Jolt), the hook's
// place in the order, target resolution and input.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/input/actions.hpp"
#include "engine/input/device_state.hpp"
#include "engine/physics/physics_world.hpp"
#include "engine/scene/camera_rig.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/follow_rig.hpp"
#include "engine/scene/scene.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
using engine::physics::PhysicsWorld;

constexpr float k_dt = 1.0F / 60.0F;

[[nodiscard]] s::FollowTarget at(const glm::vec3& p) { return s::FollowTarget{p, glm::quat(1.0F, 0.0F, 0.0F, 0.0F)}; }

// A solid half-space dot(p, n) >= d (n unit). Exact swept-sphere distance:
// how far a sphere of `radius` travels from `from` toward `to` before it
// touches the plane (0 when it starts inside or touching).
[[nodiscard]] std::optional<float> half_space_cast(const glm::vec3& n, float d, const glm::vec3& from,
                                                   const glm::vec3& to, float radius) {
    const glm::vec3 dir = to - from;
    const float len = glm::length(dir);
    const float rate = glm::dot(dir, n);
    if (len <= 0.0F || rate <= 0.0F) return std::nullopt; // moving away from (or along) the wall
    const float gap = d - radius - glm::dot(from, n);       // distance along n before touching
    if (gap <= 0.0F) return 0.0F;
    const float t = gap / rate;
    if (t > 1.0F) return std::nullopt;
    return t * len;
}

// A wall: the half-space z >= wall_z is solid. The level rig looks along -Z,
// so the camera backs away along +Z into it.
[[nodiscard]] s::FollowCastFn wall_at(const float* wall_z) {
    return [wall_z](const glm::vec3& from, const glm::vec3& to, float radius) -> std::optional<float> {
        if (wall_z == nullptr) return std::nullopt;
        return half_space_cast(glm::vec3(0.0F, 0.0F, 1.0F), *wall_z, from, to, radius);
    };
}

// The undamped anchor of a level rig whose target stands at the origin.
const glm::vec3 k_anchor(0.0F, 1.5F, 0.0F);

[[nodiscard]] s::FollowRig level_rig() {
    s::FollowRig rig;
    rig.pivot_offset = glm::vec3(0.0F, 1.5F, 0.0F);
    rig.yaw_deg = -90.0F; // looks along -Z, the camera sits at +Z of the pivot
    rig.pitch_deg = 0.0F;
    rig.distance = 6.0F;
    rig.collision_radius = 0.25F;
    return rig;
}

TEST(FollowRig, FirstUpdateSnapsAndLimitsClamp) {
    s::FollowRig rig = level_rig();
    rig.distance = 50.0F;  // past max_distance
    rig.pitch_deg = -88.0F; // past min_pitch_deg
    s::follow_rig_step(rig, at(glm::vec3(3.0F, 0.0F, -2.0F)), k_dt);
    ASSERT_TRUE(rig.state.valid);
    EXPECT_FLOAT_EQ(rig.distance, rig.max_distance);
    EXPECT_FLOAT_EQ(rig.pitch_deg, rig.min_pitch_deg);
    const s::FollowPose pose = s::follow_rig_pose(rig);
    EXPECT_NEAR(pose.distance, rig.max_distance, 1e-4F);
    EXPECT_NEAR(pose.pitch_deg, rig.min_pitch_deg, 1e-4F);
    EXPECT_NEAR(glm::length(pose.pivot - glm::vec3(3.0F, 1.5F, -2.0F)), 0.0F, 1e-5F);
}

TEST(FollowRig, PivotFollowsTheTargetRotationNotItsScale) {
    s::FollowRig rig;
    rig.pivot_offset = glm::vec3(0.5F, 1.5F, 0.0F);
    // A target turned 90 degrees about Y and scaled like the Coin Collector
    // player capsule: the offset turns with it but is not scaled.
    glm::mat4 world = glm::translate(glm::mat4(1.0F), glm::vec3(1.0F, 2.0F, 3.0F)) *
                      glm::rotate(glm::mat4(1.0F), glm::radians(90.0F), glm::vec3(0.0F, 1.0F, 0.0F)) *
                      glm::scale(glm::mat4(1.0F), glm::vec3(0.6F, 0.9F, 0.6F));
    const glm::vec3 pivot = s::follow_pivot_goal(rig, s::follow_target_of(world));
    EXPECT_NEAR(pivot.x, 1.0F, 1e-5F);
    EXPECT_NEAR(pivot.y, 3.5F, 1e-5F);
    EXPECT_NEAR(pivot.z, 2.5F, 1e-5F); // +X turned 90 degrees about Y is -Z
}

TEST(FollowRig, SpringsSettleOnTargetsAtAnyFrameRate) {
    // The same motion sampled at 30 and 240 Hz ends in the same place, and
    // mid-transition too (the springs are exact).
    auto run = [](int hz, float seconds) {
        s::FollowRig rig = level_rig();
        s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
        rig.yaw_deg = 0.0F;
        rig.distance = 3.0F;
        rig.pitch_deg = -30.0F;
        const float dt = 1.0F / static_cast<float>(hz);
        const int n = static_cast<int>(std::lround(seconds * static_cast<float>(hz)));
        for (int i = 0; i < n; ++i) {
            const float t = static_cast<float>(i + 1) * dt;
            s::follow_rig_step(rig, at(glm::vec3(t * 2.0F, 0.0F, 0.0F)), dt);
        }
        return s::follow_rig_pose(rig);
    };
    const s::FollowPose a = run(30, 0.1F);
    const s::FollowPose b = run(240, 0.1F);
    ASSERT_GT(std::abs(a.yaw_deg), 5.0F) << "still mid-transition";
    EXPECT_NEAR(a.yaw_deg, b.yaw_deg, 0.05F);
    EXPECT_NEAR(a.distance, b.distance, 1e-3F);
    // The pivot's target moves continuously, so sampling it matters a little.
    EXPECT_NEAR(glm::length(a.pivot - b.pivot), 0.0F, 0.02F);

    const s::FollowPose settled = run(60, 3.0F);
    EXPECT_NEAR(settled.yaw_deg, 0.0F, 1e-3F);
    EXPECT_NEAR(settled.pitch_deg, -30.0F, 1e-3F);
    EXPECT_NEAR(settled.distance, 3.0F, 1e-3F);
}

TEST(FollowRig, YawTakesTheShortArc) {
    s::FollowRig rig = level_rig();
    rig.yaw_deg = 170.0F;
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
    rig.yaw_deg = -170.0F; // 20 degrees away across the seam, not 340
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.02F);
    const float y = rig.state.yaw_deg;
    EXPECT_TRUE(y > 170.0F || y < -170.0F) << y;
}

TEST(FollowRig, LookAheadLeadsAMovingTargetAndIsClamped) {
    s::FollowRig rig = level_rig();
    rig.position_halflife_s = 0.0F; // isolate the lead
    rig.look_ahead_s = 0.5F;
    rig.look_ahead_max = 1.5F;
    rig.look_ahead_halflife_s = 0.0F;
    glm::vec3 p(0.0F);
    s::follow_rig_step(rig, at(p), k_dt);
    for (int i = 0; i < 30; ++i) {
        p.x += 2.0F * k_dt; // 2 m/s: a 1 m lead
        s::follow_rig_step(rig, at(p), k_dt);
    }
    EXPECT_NEAR(rig.state.pivot.x - p.x, 1.0F, 1e-3F);
    for (int i = 0; i < 30; ++i) {
        p.x += 8.0F * k_dt; // 8 m/s would lead 4 m: clamped to 1.5
        s::follow_rig_step(rig, at(p), k_dt);
    }
    EXPECT_NEAR(rig.state.pivot.x - p.x, 1.5F, 1e-3F);
    EXPECT_NEAR(rig.state.pivot.y, 1.5F, 1e-4F) << "the lead is horizontal";
}

TEST(FollowRig, TeleportedTargetCuts) {
    s::FollowRig rig = level_rig();
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), k_dt);
    s::follow_rig_step(rig, at(glm::vec3(0.0F, 0.0F, 30.0F)), k_dt); // past snap_distance
    EXPECT_NEAR(rig.state.pivot.z, 30.0F, 1e-5F);
    // A small move glides instead.
    s::follow_rig_step(rig, at(glm::vec3(0.0F, 0.0F, 31.0F)), k_dt);
    EXPECT_LT(rig.state.pivot.z, 31.0F - 1e-3F);
}

TEST(FollowRigCollision, PullsInAtOnceAndEasesOut) {
    s::FollowRig rig = level_rig();
    float wall_z = 3.0F; // pivot at z = 0, camera wants z = 6
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
    s::FollowView v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(nullptr), k_dt);
    EXPECT_NEAR(v.distance, 6.0F, 1e-5F);
    EXPECT_FALSE(v.blocked);

    // The wall appears: the very same update pulls the camera in front of it.
    v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(&wall_z), k_dt);
    EXPECT_TRUE(v.blocked);
    EXPECT_NEAR(v.distance, 3.0F - 0.25F, 1e-4F);
    EXPECT_LE(v.eye.z + rig.collision_radius, wall_z + 1e-4F) << "the sphere stays out of the wall";

    // It moves closer: in again at once.
    wall_z = 2.0F;
    v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(&wall_z), k_dt);
    EXPECT_NEAR(v.distance, 1.75F, 1e-4F);

    // It goes away: the camera eases back out, monotonically, never popping.
    float last = v.distance;
    const float first_step_limit = last + 1.0F;
    v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(nullptr), k_dt);
    EXPECT_GT(v.distance, last);
    EXPECT_LT(v.distance, first_step_limit) << "no pop out";
    for (int i = 0; i < 300; ++i) {
        last = v.distance;
        v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(nullptr), k_dt);
        EXPECT_GE(v.distance, last - 1e-6F);
    }
    EXPECT_NEAR(v.distance, 6.0F, 1e-3F);
}

TEST(FollowRigCollision, NeverPastAWallCloserThanTheMinimum) {
    // Review #314: a wall 0.1 m behind the pivot, inside collision_min_distance
    // and inside the sphere's radius. The camera must stay on the pivot's side
    // of it (not 0.5 m out, past the wall) and report too_close instead.
    s::FollowRig rig = level_rig();
    rig.collision_min_distance = 0.5F;
    const float wall_z = 0.1F;
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
    s::FollowView v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(&wall_z), k_dt);
    EXPECT_LE(v.eye.z, wall_z) << "the eye never passes the wall";
    EXPECT_TRUE(v.too_close);
    EXPECT_TRUE(rig.state.too_close);
    // The aim stays ahead of the eye: the view still looks along the heading.
    const glm::mat4 m = s::follow_view_matrix(v);
    EXPECT_NEAR(-m[2].z, -1.0F, 1e-4F);

    // A wall at 2 m: blocked, but not too close.
    s::FollowRig other = level_rig();
    other.collision_min_distance = 0.5F;
    const float far_wall = 2.0F;
    s::follow_rig_step(other, at(glm::vec3(0.0F)), 0.0F);
    const s::FollowView far = s::follow_rig_resolve(other, k_anchor, s::follow_rig_pose(other), wall_at(&far_wall), k_dt);
    EXPECT_TRUE(far.blocked);
    EXPECT_FALSE(far.too_close);
    const float pulled = v.distance;
    // Collision off: the wall is never queried and the camera eases back out
    // to the full distance.
    rig.collision = false;
    int casts = 0;
    const s::FollowCastFn counting = [&casts](const glm::vec3&, const glm::vec3&, float) -> std::optional<float> {
        ++casts;
        return 0.0F;
    };
    v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), counting, k_dt);
    EXPECT_GT(v.distance, pulled);
    for (int i = 0; i < 300; ++i) v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), counting, k_dt);
    EXPECT_NEAR(v.distance, 6.0F, 1e-3F);
    EXPECT_EQ(casts, 0);
}

TEST(FollowRigCollision, ZoomingInWhilePulledInNeverJumpsCloser) {
    s::FollowRig rig = level_rig();
    const float wall_z = 3.0F; // pulled in to 2.75 m
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
    s::FollowPose pose = s::follow_rig_pose(rig);
    s::FollowView v = s::follow_rig_resolve(rig, k_anchor, pose, wall_at(&wall_z), k_dt);
    ASSERT_NEAR(v.distance, 2.75F, 1e-4F);
    // Zoom to 3 m: still behind the wall's reach, the camera stays put.
    pose.distance = 3.0F;
    v = s::follow_rig_resolve(rig, k_anchor, pose, wall_at(&wall_z), k_dt);
    EXPECT_NEAR(v.distance, 2.75F, 1e-4F);
    // Zoom to 2 m: in front of the wall, the camera follows the zoom exactly.
    pose.distance = 2.0F;
    v = s::follow_rig_resolve(rig, k_anchor, pose, wall_at(&wall_z), k_dt);
    EXPECT_NEAR(v.distance, 2.0F, 1e-5F);
    EXPECT_FALSE(v.blocked);
    // Zooming back out unobstructed is the zoom spring's alone: no extra lag.
    const float open_wall = 100.0F;
    pose.distance = 4.0F;
    v = s::follow_rig_resolve(rig, k_anchor, pose, wall_at(&open_wall), k_dt);
    EXPECT_NEAR(v.distance, 4.0F, 1e-5F);
}

TEST(FollowRigCollision, EaseOutIsFrameRateIndependent) {
    // The same recovery sampled at 30 and 240 Hz lands on the same distance.
    auto recover = [](int hz, float seconds) {
        s::FollowRig rig = level_rig();
        const float wall_z = 1.0F;
        s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
        (void)s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(&wall_z), 0.0F);
        const float dt = 1.0F / static_cast<float>(hz);
        const int n = static_cast<int>(std::lround(seconds * static_cast<float>(hz)));
        s::FollowView v;
        for (int i = 0; i < n; ++i) v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(nullptr), dt);
        return v.distance;
    };
    const float a = recover(30, 0.2F);
    const float b = recover(240, 0.2F);
    ASSERT_LT(a, 5.0F) << "still mid-recovery";
    ASSERT_GT(a, 1.0F);
    EXPECT_NEAR(a, b, 1e-3F);
}

TEST(FollowRigCollision, PivotLeadingIntoAWallIsPulledBack) {
    // Look-ahead (or spring lag) puts the pivot 2 m ahead of the target, past
    // a wall at z = -1 (solid for z <= -1). The anchor -> pivot cast stops it
    // a radius short of the wall, so the camera stays on the target's side.
    s::FollowRig rig = level_rig();
    const s::FollowCastFn wall = [](const glm::vec3& from, const glm::vec3& to, float radius) {
        return half_space_cast(glm::vec3(0.0F, 0.0F, -1.0F), 1.0F, from, to, radius);
    };
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
    s::FollowPose pose = s::follow_rig_pose(rig);
    pose.pivot.z = -2.0F;
    const s::FollowView v = s::follow_rig_resolve(rig, k_anchor, pose, wall, k_dt);
    EXPECT_NEAR(v.aim.z, -0.75F, 1e-4F) << "pivot clamped in front of the wall";
    EXPECT_GT(v.eye.z, -1.0F);
    EXPECT_NEAR(v.distance, 6.0F, 1e-4F) << "backing away from the wall is clear";
}

TEST(FollowRigCollision, ShoulderAgainstAWallStaysOutOfIt) {
    s::FollowRig rig = level_rig();
    rig.yaw_deg = 0.0F; // looks along +X: camera-right is +Z
    rig.shoulder_offset = 1.0F;
    const float wall_z = 0.5F; // a wall 0.5 m to the right of the pivot
    s::follow_rig_step(rig, at(glm::vec3(0.0F)), 0.0F);
    const s::FollowView v = s::follow_rig_resolve(rig, k_anchor, s::follow_rig_pose(rig), wall_at(&wall_z), k_dt);
    EXPECT_NEAR(v.eye.z, 0.25F, 1e-4F) << "the shoulder stops a radius short of the wall";
    EXPECT_NEAR(v.distance, 6.0F, 1e-4F) << "backing away along -X is clear";
}

TEST(FollowRig, ViewMatrixLooksFromEyeToAim) {
    s::FollowView v;
    v.eye = glm::vec3(0.0F, 2.0F, 5.0F);
    v.aim = glm::vec3(0.0F, 2.0F, 0.0F);
    const glm::mat4 m = s::follow_view_matrix(v);
    EXPECT_NEAR(glm::length(glm::vec3(m[3]) - v.eye), 0.0F, 1e-5F);
    EXPECT_NEAR(glm::length(-glm::vec3(m[2]) - glm::vec3(0.0F, 0.0F, -1.0F)), 0.0F, 1e-5F);
    EXPECT_NEAR(glm::length(glm::vec3(m[1]) - glm::vec3(0.0F, 1.0F, 0.0F)), 0.0F, 1e-5F);
}

// ---- The system --------------------------------------------------------------

struct FollowWorld {
    entt::registry r;
    entt::entity   camera = r.create();
    entt::entity   player = r.create();
    entt::entity   hand = r.create(); // a child of the player

    FollowWorld() {
        r.emplace<s::Name>(player, "Player");
        r.emplace<s::Transform>(player);
        r.emplace<s::Transform>(hand);
        r.emplace<s::Parent>(hand, player);
        r.emplace<s::Children>(player).entities.push_back(hand);
        r.emplace<s::Transform>(camera);
        r.emplace<s::Camera>(camera);
        auto& rig = r.emplace<s::FollowRig>(camera, level_rig());
        rig.target_name = "Player";
        s::transform_system(r);
    }
    [[nodiscard]] s::FollowRig& rig() { return r.get<s::FollowRig>(camera); }
    [[nodiscard]] glm::vec3 eye() const { return glm::vec3(r.get<s::Transform>(camera).world[3]); }
};

TEST(FollowRigSystem, ResolvesTheTargetByNameAndPlacesTheCamera) {
    FollowWorld w;
    s::follow_rig_system(w.r, k_dt, {});
    EXPECT_EQ(w.rig().target, w.player);
    EXPECT_NEAR(glm::length(w.eye() - glm::vec3(0.0F, 1.5F, 6.0F)), 0.0F, 1e-4F);
    // Its lens focuses on the aim point.
    EXPECT_NEAR(w.r.get<s::Camera>(w.camera).lens.focus_distance_m, 6.0F, 1e-3F);

    // A rig without a live target leaves the camera alone.
    w.r.destroy(w.player);
    w.r.get<s::Transform>(w.camera).world = glm::mat4(1.0F);
    s::follow_rig_system(w.r, k_dt, {});
    EXPECT_EQ(w.eye(), glm::vec3(0.0F));
}

TEST(FollowRigSystem, HookAdjustsTheSolvedPoseBeforeCollision) {
    FollowWorld w;
    s::follow_rig_system(w.r, k_dt, {});
    float wall_z = 3.0F;
    std::vector<entt::entity> ignored;
    int hooks = 0;
    s::FollowEnvironment env;
    env.hook = [&](entt::entity cam, float dt, s::FollowPose& pose) {
        EXPECT_EQ(cam, w.camera);
        EXPECT_FLOAT_EQ(dt, k_dt);
        ++hooks;
        pose.distance = 2.0F; // the script asks for 2 m ...
    };
    env.cast = [&](const glm::vec3& from, const glm::vec3& to, float radius,
                   std::span<const entt::entity> ignore) {
        ignored.assign(ignore.begin(), ignore.end());
        return wall_at(&wall_z)(from, to, radius);
    };
    s::follow_rig_system(w.r, k_dt, env);
    EXPECT_EQ(hooks, 1);
    EXPECT_NEAR(w.eye().z, 2.0F, 1e-4F) << "the hook's distance, inside the wall's reach";
    // The hook does not feed back into the springs.
    EXPECT_NEAR(std::exp(w.rig().state.log_distance), 6.0F, 1e-4F);

    // ... and collision comes after it: a wall at 1.5 still pulls in.
    wall_z = 1.5F;
    s::follow_rig_system(w.r, k_dt, env);
    EXPECT_NEAR(w.eye().z, 1.25F, 1e-4F);
    // The camera, the target and the target's children are never hit.
    EXPECT_NE(std::find(ignored.begin(), ignored.end(), w.camera), ignored.end());
    EXPECT_NE(std::find(ignored.begin(), ignored.end(), w.player), ignored.end());
    EXPECT_NE(std::find(ignored.begin(), ignored.end(), w.hand), ignored.end());
}

TEST(FollowRigSystem, IgnoreListIsBoundedForHugeHierarchies) {
    // A target with more children than follow_max_ignored: the cast gets the
    // camera, the target and its first children, never more than the limit
    // (follow_physics_cast keeps them in a fixed array).
    FollowWorld w;
    auto& kids = w.r.get<s::Children>(w.player).entities;
    for (std::size_t i = 0; i < s::follow_max_ignored + 50; ++i) {
        const entt::entity c = w.r.create();
        w.r.emplace<s::Transform>(c);
        w.r.emplace<s::Parent>(c, w.player);
        kids.push_back(c);
    }
    std::size_t seen = 0;
    s::FollowEnvironment env;
    env.cast = [&](const glm::vec3&, const glm::vec3&, float, std::span<const entt::entity> ignore) {
        seen = std::max(seen, ignore.size());
        return std::optional<float>{};
    };
    s::follow_rig_system(w.r, k_dt, env);
    EXPECT_EQ(seen, s::follow_max_ignored);
}

TEST(FollowRigSystem, HookCannotMoveThePivotPastAWall) {
    // Review #314: collision has the last word over the hook. The hook moves
    // the pivot 3 m forward, past a wall at z = -1; the camera stays on the
    // target's side of it.
    FollowWorld w;
    s::FollowEnvironment env;
    env.hook = [](entt::entity, float, s::FollowPose& pose) { pose.pivot.z -= 3.0F; };
    env.cast = [](const glm::vec3& from, const glm::vec3& to, float radius, std::span<const entt::entity>) {
        return half_space_cast(glm::vec3(0.0F, 0.0F, -1.0F), 1.0F, from, to, radius);
    };
    s::follow_rig_system(w.r, k_dt, env);
    EXPECT_GT(w.eye().z, -1.0F);
    EXPECT_GT(w.rig().state.aim.z, -1.0F);
}

TEST(FollowRigSystem, ACutIsReportedOnce) {
    FollowWorld w;
    s::follow_rig_system(w.r, k_dt, {});
    EXPECT_TRUE(w.rig().state.cut) << "the first frame is a cut";
    w.rig().state.cut = false; // the application takes it
    s::follow_rig_system(w.r, k_dt, {});
    EXPECT_FALSE(w.rig().state.cut);
    w.r.get<s::Transform>(w.player).local = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 0.0F, 50.0F));
    s::transform_system(w.r);
    s::follow_rig_system(w.r, k_dt, {});
    EXPECT_TRUE(w.rig().state.cut) << "a teleported target cuts";
}

TEST(FollowRigSystem, InputOrbitsAndZoomsWithinLimits) {
    FollowWorld w;
    auto map = engine::input::parse_action_map(nlohmann::json::parse(R"({
        "actions": [
          {"name": "orbit", "type": "axis1d", "bindings": [{"composite": "1d", "negative": "key:q", "positive": "key:e"}]},
          {"name": "look", "type": "axis1d", "bindings": ["mouse:delta_y"]},
          {"name": "zoom", "type": "axis1d", "bindings": ["mouse:wheel"]}]})"));
    ASSERT_TRUE(map.has_value());
    engine::input::Actions actions;
    actions.set_map(*map);
    auto& in = w.r.emplace<s::FollowRigInput>(w.camera);
    in.orbit = "orbit";
    in.pitch_delta = "look";
    in.zoom = "zoom";
    s::FollowEnvironment env;
    env.actions = &actions;
    engine::input::DeviceState device;

    device.begin_frame();
    device.keys.set(*engine::input::key_from_name("e"));
    device.mouse_delta = glm::vec2(0.0F, 100.0F); // down: look down
    device.mouse_wheel = 2.0F;                    // in
    actions.update(device, 0.5F);
    s::follow_rig_system(w.r, 0.5F, env);
    EXPECT_NEAR(w.rig().yaw_deg, -90.0F + in.orbit_speed_deg * 0.5F, 1e-3F);
    EXPECT_NEAR(w.rig().pitch_deg, -100.0F * in.orbit_delta_deg, 1e-3F);
    EXPECT_NEAR(w.rig().distance, 6.0F / (in.zoom_step * in.zoom_step), 1e-3F);

    // Far past the limits: clamped.
    device.begin_frame();
    device.mouse_delta = glm::vec2(0.0F, 10000.0F);
    device.mouse_wheel = -100.0F;
    actions.update(device, k_dt);
    s::follow_rig_system(w.r, k_dt, env);
    EXPECT_FLOAT_EQ(w.rig().pitch_deg, w.rig().min_pitch_deg);
    EXPECT_FLOAT_EQ(w.rig().distance, w.rig().max_distance);
}

// ---- Through Jolt (A10.1 sphere cast) ------------------------------------------

TEST(FollowRigPhysics, JoltWallPullsInAndOwnBodiesAreIgnored) {
    auto created = PhysicsWorld::create();
    ASSERT_TRUE(created.has_value());
    PhysicsWorld& world = *created;
    FollowWorld w;
    // A wall 3 m behind the player (a 10 cm slab: thin, but swept), and a
    // body the player owns that encloses the whole camera path.
    PhysicsWorld::BodyParams wall;
    wall.shape = world.create_box(glm::vec3(5.0F, 5.0F, 0.05F));
    wall.position = glm::vec3(0.0F, 1.5F, 3.05F);
    wall.motion = engine::physics::Motion::static_body;
    wall.layer = engine::physics::Layer::static_body;
    ASSERT_NE(world.add_body(wall), PhysicsWorld::invalid_body);
    PhysicsWorld::BodyParams own;
    own.shape = world.create_box(glm::vec3(0.4F, 1.0F, 0.4F));
    own.position = glm::vec3(0.0F, 1.5F, 0.0F);
    own.motion = engine::physics::Motion::kinematic;
    own.layer = engine::physics::Layer::dynamic;
    own.owner = static_cast<std::uint32_t>(entt::to_integral(w.hand));
    ASSERT_NE(world.add_body(own), PhysicsWorld::invalid_body);
    world.update(PhysicsWorld::fixed_timestep);

    s::FollowEnvironment env;
    env.cast = s::follow_physics_cast(world);
    s::follow_rig_system(w.r, k_dt, env);
    EXPECT_TRUE(w.rig().state.blocked);
    EXPECT_NEAR(w.eye().z, 3.0F - 0.25F, 0.02F) << "in front of the wall, not at the hand's body";
}

TEST(FollowRigPhysics, JoltThinWallBetweenLaggingPivotAndFastTarget) {
    // Review #314: the target dashes past the end of a thin wall (10 cm, at
    // x = 2); with a slow pivot spring the damped pivot is still on the other
    // side. The anchor -> pivot cast keeps the camera on the target's side.
    auto created = PhysicsWorld::create();
    ASSERT_TRUE(created.has_value());
    PhysicsWorld& world = *created;
    PhysicsWorld::BodyParams wall;
    wall.shape = world.create_box(glm::vec3(0.05F, 3.0F, 1.0F));
    wall.position = glm::vec3(2.0F, 1.5F, 0.0F);
    wall.motion = engine::physics::Motion::static_body;
    wall.layer = engine::physics::Layer::static_body;
    ASSERT_NE(world.add_body(wall), PhysicsWorld::invalid_body);
    world.update(PhysicsWorld::fixed_timestep);

    FollowWorld w;
    w.rig().position_halflife_s = 1.0F; // a lazy pivot
    s::FollowEnvironment env;
    env.cast = s::follow_physics_cast(world);
    s::follow_rig_system(w.r, k_dt, env); // snapped at x = 0
    w.r.get<s::Transform>(w.player).local = glm::translate(glm::mat4(1.0F), glm::vec3(3.0F, 0.0F, 0.0F));
    s::transform_system(w.r);
    s::follow_rig_system(w.r, k_dt, env);
    ASSERT_LT(w.rig().state.pivot.x, 2.0F) << "the damped pivot lags behind the wall";
    EXPECT_GT(w.rig().state.aim.x, 2.0F) << "the camera's pivot is on the target's side";
    EXPECT_GT(w.eye().x, 2.0F) << "and so is the camera";
}

} // namespace
} // namespace quat::test
