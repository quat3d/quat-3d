// FlyCamera's view ownership in builds without the editor (bug: in Coin
// Collector the arrow keys flew the engine's free camera through the floor).
// A camera the game drives — a script, a G15.1 CameraRig, a parent — is the
// game's: holding WASD / arrows never moves or writes it. With no camera in
// the scene the free camera stays the view; a debug free camera renders its
// own view and leaves the game's camera alone.

#include <cstddef>

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include "app/fly_camera.hpp"
#include "app/input_runtime.hpp"
#include "app/view_owner.hpp"
#include "engine/input/device_state.hpp"
#include "engine/scene/camera_rig.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace quat::test {
namespace {

using app::FlyCamera;
using app::ViewOwner;
using app::ViewPolicy;
using engine::scene::Camera;
using engine::scene::Transform;

constexpr float k_dt = 1.0F / 60.0F;

std::size_t key(const char* name) { return *engine::input::key_from_name(name); }

// Arrows and WASD both held "forward" (the bug's input), plus Shift.
engine::input::DeviceState forward_keys() {
    engine::input::DeviceState d;
    d.keys.set(key("up"));
    d.keys.set(key("w"));
    d.keys.set(key("e"));
    return d;
}

glm::vec3 position(const entt::registry& r, entt::entity e) {
    return glm::vec3(r.get<Transform>(e).world[3]);
}

// A scene with something to frame and an authored camera looking down at it.
struct FlyCameraTest : ::testing::Test {
    engine::scene::Scene scene;
    entt::entity         camera = entt::null;

    entt::entity add_camera() {
        camera = scene.create_entity("Camera");
        scene.registry().emplace<Camera>(camera);
        scene.registry().get<Transform>(camera).local =
            glm::inverse(glm::lookAt(glm::vec3(0.0F, 5.0F, 8.0F), glm::vec3(0.0F, 1.0F, 0.0F),
                                     glm::vec3(0.0F, 1.0F, 0.0F)));
        return camera;
    }
    FlyCamera create(ViewPolicy policy, bool editor = false) {
        FlyCamera::Start start;
        start.editor = editor;
        start.policy = policy;
        return FlyCamera::create(scene, start);
    }
};

TEST_F(FlyCameraTest, ScriptedCameraInAGameIsNeverMovedByMovementKeys) {
    add_camera();
    scene.registry().emplace<engine::scene::Script>(camera).path = "follow_camera.lua";
    FlyCamera fly = create({.game_project = true});
    EXPECT_EQ(fly.owner(), ViewOwner::game);
    EXPECT_EQ(fly.driven_entity(), entt::entity{entt::null});

    const engine::input::DeviceState keys = forward_keys();
    const app::FlyAxes axes = app::fly_axes(keys, {});
    ASSERT_GT(axes.forward, 0.0F) << "the keys are held";
    entt::registry& r = scene.registry();
    for (int frame = 0; frame < 120; ++frame) {
        const glm::mat4 before = r.get<Transform>(camera).world;
        fly.fly(scene, axes, k_dt); // the frame loop's order: fly camera first ...
        EXPECT_EQ(r.get<Transform>(camera).world, before) << "frame " << frame;
        // ... then the game's script places its camera (a stand-in follow).
        const glm::vec3 eye(0.1F * static_cast<float>(frame), 4.0F, 7.0F);
        r.get<Transform>(camera).local =
            glm::inverse(glm::lookAt(eye, glm::vec3(eye.x, 1.0F, 0.0F), glm::vec3(0.0F, 1.0F, 0.0F)));
        scene.tick();
        EXPECT_NEAR(position(r, camera).y, 4.0F, 1e-4F) << "where the script put it";
    }
    fly.fly(scene, axes, k_dt);
    EXPECT_NEAR(glm::length(fly.pos - position(r, camera)), 0.0F, 1e-4F)
        << "the fly camera mirrors the game camera's pose";
    EXPECT_EQ(fly.character_wish(axes), glm::vec3(0.0F)) << "no character input either";
}

TEST_F(FlyCameraTest, ScriptedCameraOutsideAGameIsTheGamesToo) {
    add_camera();
    scene.registry().emplace<engine::scene::Script>(camera).path = "follow_camera.lua";
    FlyCamera fly = create({});
    EXPECT_EQ(fly.owner(), ViewOwner::game);
    const glm::mat4 before = scene.registry().get<Transform>(camera).world;
    for (int frame = 0; frame < 30; ++frame) fly.fly(scene, app::fly_axes(forward_keys(), {}), k_dt);
    EXPECT_EQ(scene.registry().get<Transform>(camera).world, before);
}

TEST_F(FlyCameraTest, CameraRigKeepsItsPoseUnderHeldKeys) {
    // The cozy-builder case: a G15.1 rig drives the camera from WASD actions.
    add_camera();
    auto& rig = scene.registry().emplace<engine::scene::CameraRig>(camera);
    rig.focus = glm::vec3(0.0F);
    app::InputRuntime input;
    input.init(std::filesystem::path("does-not-exist"), std::nullopt);
    FlyCamera fly = create({.game_project = true});
    ASSERT_EQ(fly.owner(), ViewOwner::game);

    const engine::input::DeviceState keys = forward_keys();
    entt::registry& r = scene.registry();
    for (int frame = 0; frame < 60; ++frame) {
        input.update(keys, k_dt, 0.0F);
        fly.fly(scene, app::fly_axes(keys, {}), k_dt);
        input.update_rigs(scene, {}, nullptr, /*rig_input=*/true, k_dt);
        const glm::mat4 rig_pose = r.get<Transform>(camera).local;
        scene.tick();
        fly.fly(scene, app::fly_axes(keys, {}), k_dt); // a second pass writes nothing either
        EXPECT_EQ(r.get<Transform>(camera).local, rig_pose) << "frame " << frame;
    }
    EXPECT_GT(position(r, camera).y, 1.0F) << "the rig keeps its camera above the ground";
}

TEST_F(FlyCameraTest, GameOwnedViewMirrorsWhicheverCameraIsActive) {
    // A cutscene: the game switches to a second camera. The fly camera's
    // position (terrain streaming, clip planes) follows the active one.
    add_camera();
    scene.registry().emplace<engine::scene::Script>(camera).path = "follow_camera.lua";
    FlyCamera fly = create({.game_project = true});
    ASSERT_EQ(fly.owner(), ViewOwner::game);
    entt::registry& r = scene.registry();
    r.get<Camera>(camera).is_active = false;
    const entt::entity cutscene = scene.create_entity("Cutscene");
    r.emplace<Camera>(cutscene);
    r.get<Transform>(cutscene).local = glm::translate(glm::mat4(1.0F), glm::vec3(30.0F, 12.0F, -4.0F));
    scene.tick();
    fly.fly(scene, app::fly_axes(forward_keys(), {}), k_dt);
    EXPECT_NEAR(glm::length(fly.pos - glm::vec3(30.0F, 12.0F, -4.0F)), 0.0F, 1e-4F);
    EXPECT_EQ(r.get<Transform>(cutscene).local,
              glm::translate(glm::mat4(1.0F), glm::vec3(30.0F, 12.0F, -4.0F)))
        << "never written";
}

TEST_F(FlyCameraTest, NoCameraInTheSceneFliesTheFreeCamera) {
    FlyCamera fly = create({.game_project = true});
    EXPECT_EQ(fly.owner(), ViewOwner::free_camera);
    const entt::entity view = fly.driven_entity();
    ASSERT_TRUE(scene.registry().valid(view)) << "the fly camera made its own view entity";
    ASSERT_TRUE(scene.registry().all_of<Camera>(view));
    EXPECT_EQ(engine::scene::find_active_camera(scene.registry()), view);

    const glm::vec3 start = fly.pos;
    engine::input::DeviceState keys;
    keys.keys.set(key("up"));
    for (int frame = 0; frame < 30; ++frame) fly.fly(scene, app::fly_axes(keys, {}), k_dt);
    EXPECT_GT(glm::dot(fly.pos - start, fly.forward()), 0.1F) << "Up flies forward";
    scene.tick();
    EXPECT_NEAR(glm::length(position(scene.registry(), view) - fly.pos), 0.0F, 1e-4F)
        << "the view entity follows the fly camera";
}

TEST_F(FlyCameraTest, StaticAuthoredCameraOutsideAGameStillFlies) {
    add_camera(); // nothing else moves it: the free camera may drive it
    FlyCamera fly = create({});
    EXPECT_EQ(fly.owner(), ViewOwner::free_camera);
    EXPECT_EQ(fly.driven_entity(), camera);
    const glm::vec3 start = position(scene.registry(), camera);
    engine::input::DeviceState keys;
    keys.keys.set(key("w"));
    for (int frame = 0; frame < 30; ++frame) fly.fly(scene, app::fly_axes(keys, {}), k_dt);
    scene.tick();
    EXPECT_GT(glm::length(position(scene.registry(), camera) - start), 0.1F);
}

TEST_F(FlyCameraTest, DebugFreeCameraRendersItsOwnViewAndLeavesTheGamesAlone) {
    add_camera();
    scene.registry().emplace<engine::scene::Script>(camera).path = "follow_camera.lua";
    FlyCamera fly = create({.game_project = true, .debug_free_camera = true});
    EXPECT_EQ(fly.owner(), ViewOwner::debug_free);
    EXPECT_TRUE(fly.renders_own_view());
    EXPECT_EQ(fly.driven_entity(), entt::entity{entt::null});
    const glm::mat4 before = scene.registry().get<Transform>(camera).world;
    const glm::vec3 start = fly.pos;
    for (int frame = 0; frame < 30; ++frame) fly.fly(scene, app::fly_axes(forward_keys(), {}), k_dt);
    EXPECT_GT(glm::length(fly.pos - start), 0.1F) << "the debug camera flies";
    EXPECT_EQ(scene.registry().get<Transform>(camera).world, before);
}

TEST_F(FlyCameraTest, EditorFlyCameraNeverTouchesTheScene) {
    add_camera();
    FlyCamera fly = create({}, /*editor=*/true);
    EXPECT_EQ(fly.driven_entity(), entt::entity{entt::null});
    EXPECT_FALSE(fly.renders_own_view()) << "the editor picks its view itself";
    const glm::mat4 before = scene.registry().get<Transform>(camera).world;
    const glm::vec3 start = fly.pos;
    for (int frame = 0; frame < 30; ++frame) fly.fly(scene, app::fly_axes(forward_keys(), {}), k_dt);
    EXPECT_GT(glm::length(fly.pos - start), 0.1F);
    EXPECT_EQ(scene.registry().get<Transform>(camera).world, before);

    engine::scene::Scene empty;
    FlyCamera::Start start_editor;
    start_editor.editor = true;
    (void)FlyCamera::create(empty, start_editor);
    EXPECT_EQ(engine::scene::find_active_camera(empty.registry()), entt::entity{entt::null})
        << "no camera entity is created for the editor's view";
}

TEST(FlyAxes, GateFreezesKeyGroups) {
    engine::input::DeviceState d;
    d.keys.set(key("up"));
    d.keys.set(key("d"));
    const app::FlyAxes both = app::fly_axes(d, {});
    EXPECT_EQ(both.forward, 1.0F);
    EXPECT_EQ(both.right, 1.0F);
    const app::FlyAxes no_arrows = app::fly_axes(d, {.wasd = true, .arrows = false});
    EXPECT_EQ(no_arrows.forward, 0.0F);
    EXPECT_EQ(no_arrows.right, 1.0F);
    const app::FlyAxes no_wasd = app::fly_axes(d, {.wasd = false, .arrows = true});
    EXPECT_EQ(no_wasd.forward, 1.0F);
    EXPECT_EQ(no_wasd.right, 0.0F);
    d.keys.set(key("down"));
    EXPECT_EQ(app::fly_axes(d, {}).forward, 0.0F) << "opposite keys cancel";
}

} // namespace
} // namespace quat::test
