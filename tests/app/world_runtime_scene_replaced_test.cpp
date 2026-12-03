// #503: replacing the scene (the editor's File > New / Open and the remote
// scene.load, which both call WorldRuntime::on_scene_replaced — the latter
// through RemoteBridgeTargets::scene_replaced) drops the old scene's navmesh
// and re-arms the auto-bake, so agents of the new scene never path on the
// old geometry.

#include <gtest/gtest.h>

#include "app/remote_bridge.hpp"
#include "app/world_runtime.hpp"
#include "engine/scene/scene.hpp"
#include "nav/nav_fixtures.hpp"

namespace {

TEST(WorldRuntimeSceneReplaced, TheRemoteLoadPathDropsTheNavmesh) {
    engine::scene::Scene old_scene;
    (void)quat::test::add_box(old_scene.registry(), {0.0F, -0.5F, 0.0F}, {10.0F, 0.5F, 10.0F});
    auto mesh = quat::test::bake(old_scene.registry());
    ASSERT_TRUE(mesh.has_value()) << mesh.error().message;
    ASSERT_TRUE(mesh->valid());

    quat::app::WorldRuntime world;
    world.navmesh().mesh = std::move(*mesh);
    world.navmesh().auto_bake = false;

    // What remote_bridge's load_scene calls once the file has loaded.
    quat::app::RemoteBridgeTargets targets;
    world.fill_remote_targets(targets);
    ASSERT_TRUE(targets.scene_replaced) << "the remote load path reaches the world runtime";
    targets.scene_replaced("scene loaded");

    EXPECT_FALSE(world.navmesh().mesh.valid()) << "the old scene's navmesh is gone";
    EXPECT_TRUE(world.navmesh().auto_bake) << "agents of the new scene get a fresh bake";
    EXPECT_NE(world.navmesh().status.find("scene loaded"), std::string::npos);
    EXPECT_EQ(world.demo_root(), entt::entity{entt::null});
}

} // namespace
