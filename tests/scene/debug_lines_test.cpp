// Debug overlay geometry (issue #277): the world-space wireframes the
// debug-line pass draws and debug.shapes returns.

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/animation/skeleton.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/debug_lines.hpp"

namespace {

namespace s = engine::scene;
namespace anim = engine::animation;

constexpr float k_eps = 1e-4F;

entt::entity collider(entt::registry& r, s::ColliderShape shape, const glm::vec3& half,
                      const glm::vec3& at, bool sensor = false) {
    const entt::entity e = r.create();
    r.emplace<s::Transform>(e).world = glm::translate(glm::mat4(1.0F), at);
    s::Collider& c = r.emplace<s::Collider>(e);
    c.shape = shape;
    c.half_extents = half;
    c.is_sensor = sensor;
    return e;
}

s::DebugOverlays only_colliders() {
    s::DebugOverlays o;
    o.colliders = true;
    return o;
}

TEST(DebugLines, NothingWhenEveryOverlayIsOff) {
    entt::registry r;
    collider(r, s::ColliderShape::box, glm::vec3(1.0F), glm::vec3(0.0F));
    const s::DebugLines lines = s::collect_debug_lines(r, s::DebugOverlays{});
    EXPECT_TRUE(lines.segments.empty());
    EXPECT_FALSE(lines.truncated);
}

TEST(DebugLines, BoxIsTwelveEdgesOfTheTransformedBox) {
    entt::registry     r;
    const entt::entity e =
        collider(r, s::ColliderShape::box, glm::vec3(1.0F, 2.0F, 3.0F), glm::vec3(10, 0, 0));
    const s::DebugLines lines = s::collect_debug_lines(r, only_colliders());
    ASSERT_EQ(lines.segments.size(), 12U);
    for (const s::DebugSegment& seg : lines.segments) {
        EXPECT_EQ(seg.entity, entt::to_integral(e));
        EXPECT_EQ(seg.kind, s::DebugShapeKind::collider);
        EXPECT_EQ(seg.rgba, s::k_debug_static_rgba) << "no RigidBody: static";
        // Every corner is at (10 +- 1, +-2, +-3), and each edge changes one axis.
        for (const glm::vec3& p : {seg.a, seg.b}) {
            EXPECT_NEAR(std::abs(p.x - 10.0F), 1.0F, k_eps);
            EXPECT_NEAR(std::abs(p.y), 2.0F, k_eps);
            EXPECT_NEAR(std::abs(p.z), 3.0F, k_eps);
        }
        const glm::vec3 d = glm::abs(seg.b - seg.a);
        const int       axes = (d.x > k_eps ? 1 : 0) + (d.y > k_eps ? 1 : 0) + (d.z > k_eps ? 1 : 0);
        EXPECT_EQ(axes, 1);
    }
}

TEST(DebugLines, SphereRingsLieOnTheRadius) {
    entt::registry r;
    collider(r, s::ColliderShape::sphere, glm::vec3(0.5F), glm::vec3(0, 3, 0));
    const s::DebugLines lines = s::collect_debug_lines(r, only_colliders());
    ASSERT_EQ(lines.segments.size(), 3U * 24U);
    for (const s::DebugSegment& seg : lines.segments) {
        EXPECT_NEAR(glm::length(seg.a - glm::vec3(0, 3, 0)), 0.5F, k_eps);
        EXPECT_NEAR(glm::length(seg.b - glm::vec3(0, 3, 0)), 0.5F, k_eps);
    }
}

TEST(DebugLines, CapsuleSpansItsHalfHeightPlusRadius) {
    entt::registry r;
    collider(r, s::ColliderShape::capsule, glm::vec3(0.25F, 1.0F, 0.25F), glm::vec3(0.0F));
    const s::DebugLines lines = s::collect_debug_lines(r, only_colliders());
    ASSERT_EQ(lines.segments.size(), 2U * 3U * 24U + 4U);
    float top = -1e9F;
    float bottom = 1e9F;
    for (const s::DebugSegment& seg : lines.segments) {
        top = std::max({top, seg.a.y, seg.b.y});
        bottom = std::min({bottom, seg.a.y, seg.b.y});
    }
    EXPECT_NEAR(top, 1.25F, k_eps);
    EXPECT_NEAR(bottom, -1.25F, k_eps);
}

TEST(DebugLines, ColoursAndFiltersByBodyKind) {
    entt::registry     r;
    const entt::entity dyn =
        collider(r, s::ColliderShape::box, glm::vec3(1.0F), glm::vec3(0.0F));
    r.emplace<s::RigidBody>(dyn).motion = s::BodyMotion::dynamic;
    const entt::entity trigger =
        collider(r, s::ColliderShape::box, glm::vec3(1.0F), glm::vec3(5.0F), /*sensor=*/true);
    collider(r, s::ColliderShape::box, glm::vec3(1.0F), glm::vec3(-5.0F));

    s::DebugLines lines = s::collect_debug_lines(r, only_colliders());
    ASSERT_EQ(lines.segments.size(), 36U);
    for (const s::DebugSegment& seg : lines.segments) {
        if (seg.entity == entt::to_integral(dyn)) {
            EXPECT_EQ(seg.rgba, s::k_debug_dynamic_rgba);
        } else if (seg.entity == entt::to_integral(trigger)) {
            EXPECT_EQ(seg.rgba, s::k_debug_sensor_rgba);
        } else {
            EXPECT_EQ(seg.rgba, s::k_debug_static_rgba);
        }
    }

    s::DebugOverlays o = only_colliders();
    o.sensors = false;
    o.static_bodies = false;
    lines = s::collect_debug_lines(r, o);
    ASSERT_EQ(lines.segments.size(), 12U);
    EXPECT_EQ(lines.segments[0].entity, entt::to_integral(dyn));

    // One entity only.
    s::DebugLineInput in;
    in.only = trigger;
    lines = s::collect_debug_lines(r, only_colliders(), in);
    ASSERT_EQ(lines.segments.size(), 12U);
    EXPECT_EQ(lines.segments[0].entity, entt::to_integral(trigger));
}

TEST(DebugLines, StopsAtTheBudgetAndSaysSo) {
    entt::registry r;
    for (int i = 0; i < 10; ++i) {
        collider(r, s::ColliderShape::box, glm::vec3(1.0F), glm::vec3(static_cast<float>(i)));
    }
    s::DebugLineInput in;
    in.max_segments = 30;
    const s::DebugLines lines = s::collect_debug_lines(r, only_colliders(), in);
    EXPECT_EQ(lines.segments.size(), 30U);
    EXPECT_TRUE(lines.truncated);
}

TEST(DebugLines, NavmeshEdgesAreLiftedAndOwnedByNoEntity) {
    entt::registry                                   r;
    const std::vector<std::pair<glm::vec3, glm::vec3>> edges{
        {glm::vec3(0, 0, 0), glm::vec3(1, 0, 0)}, {glm::vec3(1, 0, 0), glm::vec3(1, 0, 1)}};
    s::DebugOverlays o;
    o.navmesh = true;
    s::DebugLineInput in;
    in.nav_edges = edges;
    s::DebugLines lines = s::collect_debug_lines(r, o, in);
    ASSERT_EQ(lines.segments.size(), 2U);
    EXPECT_EQ(lines.segments[0].kind, s::DebugShapeKind::navmesh);
    EXPECT_EQ(lines.segments[0].rgba, s::k_debug_navmesh_rgba);
    EXPECT_EQ(lines.segments[0].entity, 0xFFFFFFFFU);
    EXPECT_NEAR(lines.segments[1].b.y, 0.05F, k_eps);
    EXPECT_NEAR(lines.segments[1].b.z, 1.0F, k_eps);

    in.only = r.create(); // an entity filter leaves the navmesh out
    lines = s::collect_debug_lines(r, o, in);
    EXPECT_TRUE(lines.segments.empty());
}

TEST(DebugLines, JointsDrawBonesFromTheSkinningMatrices) {
    engine::asset::AssetManager assets;
    entt::registry              r;
    const auto skel = assets.load<anim::SkeletonAsset>("rig", [](const auto&) {
        anim::SkeletonAsset s;
        s.joints.resize(2);
        s.joints[0].parent = -1;
        s.joints[1].parent = 0;
        // Inverse binds that are not identity: the overlay must undo them.
        s.joints[0].inverse_bind = glm::translate(glm::mat4(1.0F), glm::vec3(0, -1, 0));
        s.joints[1].inverse_bind = glm::translate(glm::mat4(1.0F), glm::vec3(0, -2, 0));
        return s;
    });
    ASSERT_TRUE(skel.is_loaded());
    const entt::entity e = r.create();
    // Joint world transforms (0, 1, 0) and (3, 2, 0): skinning = world * inverse bind.
    const glm::mat4 w0 = glm::translate(glm::mat4(1.0F), glm::vec3(0, 1, 0));
    const glm::mat4 w1 = glm::translate(glm::mat4(1.0F), glm::vec3(3, 2, 0));
    r.emplace<s::SkinnedMesh>(e, skel,
                              std::vector<glm::mat4>{w0 * (*skel).joints[0].inverse_bind,
                                                     w1 * (*skel).joints[1].inverse_bind});
    s::DebugOverlays o;
    o.joints = true;
    const s::DebugLines lines = s::collect_debug_lines(r, o);
    // A cross (3 segments) per joint plus one bone.
    ASSERT_EQ(lines.segments.size(), 7U);
    const auto bone = std::find_if(lines.segments.begin(), lines.segments.end(),
                                   [](const s::DebugSegment& seg) {
                                       return seg.rgba == s::k_debug_bone_rgba;
                                   });
    ASSERT_NE(bone, lines.segments.end());
    EXPECT_NEAR(glm::length(bone->a - glm::vec3(0, 1, 0)), 0.0F, k_eps);
    EXPECT_NEAR(glm::length(bone->b - glm::vec3(3, 2, 0)), 0.0F, k_eps);
    EXPECT_EQ(bone->kind, s::DebugShapeKind::joint);
    EXPECT_EQ(bone->entity, entt::to_integral(e));
}

TEST(DebugLines, RoutesAreLoopedPolylinesWithMarkers) {
    entt::registry     r;
    const entt::entity e = r.create();
    s::PatrolRoute&    route = r.emplace<s::PatrolRoute>(e);
    route.points = {glm::vec3(0, 0, 0), glm::vec3(4, 0, 0), glm::vec3(4, 0, 4)};
    route.loop = true;
    s::DebugOverlays o;
    o.routes = true;
    const s::DebugLines lines = s::collect_debug_lines(r, o);
    // 3 markers x 3 segments + 3 legs (the last closes the loop).
    ASSERT_EQ(lines.segments.size(), 12U);
    const auto legs = std::count_if(
        lines.segments.begin(), lines.segments.end(),
        [](const s::DebugSegment& seg) { return glm::length(seg.b - seg.a) > 1.0F; });
    EXPECT_EQ(legs, 3);
}

// Overlays never appear unless asked for (#277): the defaults draw nothing,
// so CI screenshot rows and games without the editor are unchanged.
TEST(DebugLines, DefaultOverlaysDrawNothing) {
    EXPECT_FALSE(s::DebugOverlays{}.any());
    entt::registry r;
    collider(r, s::ColliderShape::box, glm::vec3(1.0F), glm::vec3(0.0F));
    r.emplace<s::PatrolRoute>(r.create()).points = {glm::vec3(0.0F), glm::vec3(1.0F)};
    const std::vector<std::pair<glm::vec3, glm::vec3>> edges{{glm::vec3(0.0F), glm::vec3(1.0F)}};
    s::DebugLineInput in;
    in.nav_edges = edges;
    EXPECT_TRUE(s::collect_debug_lines(r, s::DebugOverlays{}, in).segments.empty());
}

} // namespace
