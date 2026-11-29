// Regression (v0.1.0 bug report): in the packaged Coin Collector, moving with
// the arrow keys flew the engine's free camera along its downward-pitched
// forward vector, overwrote the follow script's camera every frame, and the
// view dived through the floor. The game's scene runs here with its real
// scripts, the G5 action map and the player's view policy, in the frame
// loop's order (actions -> fly camera -> simulation), with "up" held: the
// camera must stay above the ground and keep looking at the player.

#include <filesystem>
#include <fstream>
#include <iterator>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "app/fly_camera.hpp"
#include "app/input_runtime.hpp"
#include "engine/input/device_state.hpp"
#include "engine/physics/physics_world.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/script/script_runtime.hpp"
#include "support/expect_ok.hpp"

namespace quat::test {
namespace {

namespace fs = std::filesystem;
using namespace engine::scene;

const fs::path k_game = fs::path(QUAT_PROJECT_ROOT) / "games" / "coin-collector";

TEST(CoinCollectorCamera, HoldingUpKeepsTheFollowCameraAboveTheGround) {
    std::ifstream in(k_game / "assets" / "scenes" / "coin_collector.json");
    ASSERT_TRUE(in) << "games/coin-collector/assets/scenes/coin_collector.json";
    const nlohmann::json doc =
        nlohmann::json::parse(std::string(std::istreambuf_iterator<char>(in), {}), nullptr, false);
    ASSERT_TRUE(doc.is_object());

    Scene scene;
    entt::registry& r = scene.registry();
    entt::entity player = entt::null;
    entt::entity camera = entt::null;
    for (const nlohmann::json& je : doc["entities"]) {
        const entt::entity e = scene.create_entity(je["name"].get<std::string>());
        for (const auto& [field, value] : je.items()) {
            if (field == "name" || field == "parent") continue; // every entity is a root
            ASSERT_OK(apply_component(r, e, field, value, /*strict=*/true)) << field;
        }
        if (je["name"] == "Player") player = e;
        if (je["name"] == "Camera") camera = e;
    }
    ASSERT_NE(player, entt::entity{entt::null});
    ASSERT_NE(camera, entt::entity{entt::null});
    scene.tick(0.0F);
    (void)promote_collider_only_bodies(r); // as Play does

    // The player's configuration: a game project, no debug free camera.
    app::FlyCamera::Start start;
    start.policy = app::ViewPolicy{.game_project = true, .debug_free_camera = false};
    app::FlyCamera fly = app::FlyCamera::create(scene, start);
    ASSERT_EQ(fly.owner(), app::ViewOwner::game);

    auto world = engine::physics::PhysicsWorld::create();
    ASSERT_OK(world);
    app::InputRuntime input;
    input.init(k_game, std::nullopt);
    engine::input::DeviceState device;
    engine::script::ScriptRuntime runtime(
        engine::script::ScriptRuntime::Options{k_game / "assets" / "scripts", {}, false});
    engine::script::ScriptServices services;
    services.physics = &*world;
    services.input = &device;
    services.actions = &input.actions();
    runtime.set_services(services);
    ASSERT_OK(runtime.start(scene));

    const float dt = 1.0F / 60.0F;
    const glm::vec3 player_start = glm::vec3(r.get<Transform>(player).world[3]);
    float view_yaw = 0.0F;
    for (int frame = 0; frame < 240; ++frame) {
        device.begin_frame();
        device.keys.reset();
        if (frame >= 10) device.keys.set(*engine::input::key_from_name("up"));
        input.update(device, dt, view_yaw);
        fly.fly(scene, app::fly_axes(device, {}), dt);
        scene.tick(0.0F);
        character_system(r, *world, dt);
        physics_system(r, *world, dt);
        runtime.dispatch_triggers(*world);
        runtime.update(dt);
        scene.tick(0.0F);

        const glm::mat4& cam_world = r.get<Transform>(camera).world;
        const glm::vec3 eye(cam_world[3]);
        const glm::vec3 view_forward = -glm::vec3(cam_world[2]);
        view_yaw = std::atan2(view_forward.z, view_forward.x);
        const glm::vec3 focus = glm::vec3(r.get<Transform>(player).world[3]) + glm::vec3(0.0F, 1.0F, 0.0F);
        ASSERT_GT(eye.y, 1.0F) << "frame " << frame << ": the camera went below the floor";
        ASSERT_GT(glm::dot(glm::normalize(view_forward), glm::normalize(focus - eye)), 0.99F)
            << "frame " << frame << ": the camera stopped looking at the player";
    }

    const glm::vec3 player_end = glm::vec3(r.get<Transform>(player).world[3]);
    EXPECT_LT(player_end.z, player_start.z - 2.0F) << "up walked the player forward (-Z)";
    const glm::vec3 eye(r.get<Transform>(camera).world[3]);
    EXPECT_NEAR(eye.y - player_end.y, 4.0F, 1.0F) << "the follow script's height";
    EXPECT_NEAR(eye.z - player_end.z, 7.0F, 1.5F) << "the follow script's distance";
    for (const auto& s : runtime.statuses()) {
        EXPECT_EQ(s.state, engine::script::ScriptStatus::State::ok) << s.path << ": " << s.message;
    }
}

} // namespace
} // namespace quat::test
