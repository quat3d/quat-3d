// choose_view_owner (app/view_owner.hpp): who moves the view in builds
// without the editor. A game owns the cameras it authors; the free camera is
// the fallback view and a developer's opt-in.

#include <string>

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include "app/view_owner.hpp"
#include "engine/scene/camera_rig.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/follow_rig.hpp"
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
    const entt::entity follower = camera(); // G15.2
    r.emplace<engine::scene::FollowRig>(follower);
    const entt::entity child = camera();
    const entt::entity cart = scene.create_entity("cart");
    r.emplace_or_replace<engine::scene::Parent>(child, cart);
    for (const entt::entity e : {scripted, rigged, follower, child}) {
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

TEST_F(ViewOwnerTest, RemoteControlIsRefusedOnlyWhileTheGameOwnsTheView) {
    EXPECT_TRUE(app::check_remote_view_control(ViewOwner::free_camera).has_value());
    EXPECT_TRUE(app::check_remote_view_control(ViewOwner::debug_free).has_value());
    const auto refused = app::check_remote_view_control(ViewOwner::game);
    ASSERT_FALSE(refused.has_value());
    EXPECT_NE(refused.error().message.find("the game owns the view"), std::string::npos);
    EXPECT_NE(refused.error().message.find("QUAT_FREE_CAMERA"), std::string::npos)
        << "the error says how to get a debug view";
}

TEST_F(ViewOwnerTest, RemoteLensReachesOnlyACameraTheFreeCameraDrives) {
    const entt::entity c = camera();
    const engine::scene::Camera authored = r.get<engine::scene::Camera>(c);
    engine::renderer::PhysicalCamera lens;
    lens.aperture_f = 2.0F;
    lens.focal_length_mm = 85.0F;

    app::sync_remote_view_to_scene(r, ViewOwner::game, 0.3F, lens);
    EXPECT_EQ(r.get<engine::scene::Camera>(c).fov_y, authored.fov_y) << "the game's camera is untouched";
    EXPECT_EQ(r.get<engine::scene::Camera>(c).lens.aperture_f, authored.lens.aperture_f);
    app::sync_remote_view_to_scene(r, ViewOwner::debug_free, 0.3F, lens);
    EXPECT_EQ(r.get<engine::scene::Camera>(c).fov_y, authored.fov_y)
        << "the debug view renders from the fly camera's own lens";

    app::sync_remote_view_to_scene(r, ViewOwner::free_camera, 0.3F, lens);
    EXPECT_EQ(r.get<engine::scene::Camera>(c).fov_y, 0.3F);
    EXPECT_EQ(r.get<engine::scene::Camera>(c).lens.aperture_f, 2.0F);
}

TEST_F(ViewOwnerTest, ActiveCameraViewReportsTheRenderedCamera) {
    EXPECT_FALSE(app::active_camera_view(r).has_value());
    const entt::entity c = camera();
    auto& cam = r.get<engine::scene::Camera>(c);
    cam.near_z = 0.25F;
    cam.far_z = 500.0F;
    r.get<engine::scene::Transform>(c).local =
        glm::translate(glm::mat4(1.0F), glm::vec3(1.0F, 5.0F, 8.0F));
    scene.tick();
    const auto view = app::active_camera_view(r);
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(view->position, glm::vec3(1.0F, 5.0F, 8.0F));
    EXPECT_FLOAT_EQ(view->near_z, 0.25F) << "authored clip planes, not derived ones";
    EXPECT_FLOAT_EQ(view->far_z, 500.0F);
    EXPECT_FLOAT_EQ(view->fov_y, cam.fov_y);
}

} // namespace
} // namespace quat::test
