// choose_view_owner (app/view_owner.hpp): who moves the view in builds
// without the editor. A game owns the cameras it authors; the free camera is
// the fallback view and a developer's opt-in.

#include <gtest/gtest.h>

#include "app/view_owner.hpp"
#include "engine/scene/camera_rig.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace quat::test {
namespace {

using app::ViewOwner;
using app::ViewPolicy;

struct ViewOwnerTest : ::testing::Test {
    engine::scene::Scene scene;
    entt::registry&      r = scene.registry();
    entt::entity camera() {
        const entt::entity e = scene.create_entity("Camera");
        r.emplace<engine::scene::Camera>(e);
        return e;
    }
};

TEST_F(ViewOwnerTest, NoCameraMeansTheFreeCamera) {
    EXPECT_EQ(app::choose_view_owner(r, entt::null, {}), ViewOwner::free_camera);
    EXPECT_EQ(app::choose_view_owner(r, entt::null, {.game_project = true}), ViewOwner::free_camera);
    EXPECT_EQ(app::choose_view_owner(r, entt::null, {.debug_free_camera = true}),
              ViewOwner::free_camera)
        << "nothing to protect: the free camera drives its own entity";
}

TEST_F(ViewOwnerTest, AGameOwnsEveryCameraItAuthors) {
    const entt::entity c = camera();
    EXPECT_FALSE(app::game_controls_camera(r, c));
    EXPECT_EQ(app::choose_view_owner(r, c, {.game_project = true}), ViewOwner::game);
    EXPECT_EQ(app::choose_view_owner(r, c, {}), ViewOwner::free_camera)
        << "a static scene-file camera outside a game: the free camera may drive it";
}

TEST_F(ViewOwnerTest, ScriptsRigsAndParentsControlTheCamera) {
    const entt::entity scripted = camera();
    r.emplace<engine::scene::Script>(scripted).path = "follow_camera.lua";
    const entt::entity rigged = camera();
    r.emplace<engine::scene::CameraRig>(rigged);
    const entt::entity child = camera();
    const entt::entity cart = scene.create_entity("cart");
    r.emplace_or_replace<engine::scene::Parent>(child, cart);
    for (const entt::entity e : {scripted, rigged, child}) {
        EXPECT_TRUE(app::game_controls_camera(r, e));
        EXPECT_EQ(app::choose_view_owner(r, e, {}), ViewOwner::game);
    }
    const entt::entity root = camera();
    r.emplace_or_replace<engine::scene::Parent>(root, entt::entity{entt::null});
    EXPECT_FALSE(app::game_controls_camera(r, root)) << "a root's null parent moves nothing";
}

TEST_F(ViewOwnerTest, DebugFreeCameraTakesTheViewWithoutTheCamera) {
    const entt::entity c = camera();
    r.emplace<engine::scene::Script>(c).path = "follow_camera.lua";
    EXPECT_EQ(app::choose_view_owner(r, c, {.game_project = true, .debug_free_camera = true}),
              ViewOwner::debug_free);
}

} // namespace
} // namespace quat::test
