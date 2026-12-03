// Since G15.2 the camera is the engine's follow rig (follow_rig on the Camera
// entity, with follow_camera.lua's on_camera on top), run here as the app
// runs it (app::update_follow_rigs, after the simulation).
//
// Regression (v0.1.0 bug report): in the packaged Coin Collector, moving with
// the arrow keys flew the engine's free camera along its downward-pitched
// forward vector, overwrote the follow script's camera every frame, and the
// view dived through the floor. The game's scene runs here with its real
// scripts, the G5 action map and the player's view policy, in the frame
// loop's order (actions -> fly camera -> simulation), with "up" held: the
// camera must stay above the ground and keep looking at the player.
//
// Since G17.1 the game's scripts use its native module (coin_spin component,
// require("coin_collector").ring_position). Engine tests may not link a
// sample (layering_check), so this test registers a stand-in with the same
// surface through the public Registrar and loads it the way the player does
// (ModuleSet, ScriptRuntime::Options::modules / module_call). The camera is
// what is under test; the coins only need to exist. #210 tracks an
// end-to-end check against the real module.

#include <cmath>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "app/fly_camera.hpp"
#include "app/follow_rigs.hpp"
#include "app/input_runtime.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/game/module.hpp"
#include "engine/game/module_set.hpp"
#include "engine/input/device_state.hpp"
#include "engine/physics/physics_world.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/script/script_runtime.hpp"
#include "engine/script/script_source.hpp"
#include "support/expect_ok.hpp"

namespace quat::test {
namespace {

namespace fs = std::filesystem;
using namespace engine::scene;

const fs::path k_game = fs::path(QUAT_PROJECT_ROOT) / "games" / "coin-collector";

// The stand-in for Coin Collector's module: the fields game.lua writes and
// the ring layout it reads. The real one is
// games/coin-collector/module/coin_module.cpp (which names this test back);
// CoinCollectorCamera.StandInMatchesTheGameModule checks the names against
// its source so the two cannot drift apart silently.
constexpr const char* k_stand_in_component = "coin_spin";
constexpr const char* k_stand_in_fields[] = {"spin_speed", "bob_height"};
constexpr const char* k_stand_in_lua_module = "coin_collector";
constexpr const char* k_stand_in_lua_function = "ring_position";

struct CoinSpinStandIn {
    float spin_speed = 180.0F;
    float bob_height = 0.15F;
};

std::expected<void, engine::core::Error> register_coin_stand_in(engine::game::Registrar& registrar) {
    registrar.component<CoinSpinStandIn>(
        k_stand_in_component, "Coin Collector's coin (test stand-in)",
        engine::game::ComponentFields<CoinSpinStandIn>()
            .field(k_stand_in_fields[0], &CoinSpinStandIn::spin_speed)
            .field(k_stand_in_fields[1], &CoinSpinStandIn::bob_height));
    registrar.lua_module(
        {.name = k_stand_in_lua_module,
         .functions = {{.name = k_stand_in_lua_function,
                        .fn = [](engine::game::SystemContext&, const nlohmann::json& args)
                            -> std::expected<nlohmann::json, engine::core::Error> {
                            std::int64_t index = 0;
                            std::int64_t count = 0;
                            float        radius = 0.0F;
                            if (args.size() != 3 || !engine::core::JsonFields::read_int(args[0], index) ||
                                !engine::core::JsonFields::read_int(args[1], count) ||
                                !engine::core::JsonFields::read_float(args[2], radius) || count <= 0) {
                                return std::unexpected(engine::core::Error{"expected (index, count, radius)"});
                            }
                            const float angle = static_cast<float>(index) / static_cast<float>(count) *
                                                6.28318530718F;
                            return nlohmann::json::array(
                                {std::cos(angle) * radius, 1.0F, std::sin(angle) * radius});
                        }}}});
    return {};
}

// Unregisters the stand-in's components from the process-wide registry.
struct ModuleComponentsGuard {
    const engine::game::ModuleSet* set = nullptr;
    ~ModuleComponentsGuard() {
        if (set == nullptr) return;
        for (const std::string& name : set->components()) (void)component_registry().remove(name);
    }
};

// The stand-in registers only names the real module registers too: its
// component, each of its fields, its Lua module and function, each as a
// string literal in coin_module.cpp's registration (read as text: engine
// tests may not link the sample).
TEST(CoinCollectorCamera, StandInMatchesTheGameModule) {
    std::ifstream in(k_game / "module" / "coin_module.cpp");
    ASSERT_TRUE(in) << "games/coin-collector/module/coin_module.cpp";
    const std::string source{std::istreambuf_iterator<char>(in), {}};
    const auto quoted = [](const char* name) { return std::string("\"") + name + "\""; };
    EXPECT_NE(source.find(quoted(k_stand_in_component)), std::string::npos)
        << "the game's module no longer registers component " << k_stand_in_component;
    for (const char* field : k_stand_in_fields) {
        EXPECT_NE(source.find(".field(" + quoted(field)), std::string::npos)
            << "the game's coin_spin no longer has field " << field;
    }
    EXPECT_NE(source.find(".name = " + quoted(k_stand_in_lua_module)), std::string::npos)
        << "the game's Lua module is no longer " << k_stand_in_lua_module;
    EXPECT_NE(source.find(".name = " + quoted(k_stand_in_lua_function)), std::string::npos)
        << "the game's Lua module no longer has " << k_stand_in_lua_function;
}

TEST(CoinCollectorCamera, HoldingUpKeepsTheFollowCameraAboveTheGround) {
    std::ifstream in(k_game / "assets" / "scenes" / "coin_collector.json");
    ASSERT_TRUE(in) << "games/coin-collector/assets/scenes/coin_collector.json";
    const nlohmann::json doc =
        nlohmann::json::parse(std::string(std::istreambuf_iterator<char>(in), {}), nullptr, false);
    ASSERT_TRUE(doc.is_object());

    const engine::game::ModuleEntry modules[] = {{"coin_collector", &register_coin_stand_in}};
    auto module_set = engine::game::ModuleSet::load(modules, component_registry(), {});
    ASSERT_OK(module_set);
    const ModuleComponentsGuard unregister{&*module_set};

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
    engine::game::Services module_services{.physics = &*world, .project_root = k_game};
    engine::script::ScriptRuntime::Options options{.scripts = engine::script::project_scripts(k_game)};
    options.modules.assign(module_set->lua_modules().begin(), module_set->lua_modules().end());
    options.module_call = [&module_services](Scene& s, std::uint64_t frame,
                                             const engine::script::LuaFunction& fn,
                                             const nlohmann::json& args) {
        engine::game::SystemContext context(s, module_services, frame);
        return fn(context, args);
    };
    engine::script::ScriptRuntime runtime(std::move(options));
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
        app::update_follow_rigs(r, &*world, &runtime, &input.actions(), dt);

        const glm::mat4& cam_world = r.get<Transform>(camera).world;
        const glm::vec3 eye(cam_world[3]);
        const glm::vec3 view_forward = -glm::vec3(cam_world[2]);
        view_yaw = std::atan2(view_forward.z, view_forward.x);
        const glm::vec3 focus = glm::vec3(r.get<Transform>(player).world[3]) + glm::vec3(0.0F, 1.0F, 0.0F);
        ASSERT_GT(eye.y, 1.0F) << "frame " << frame << ": the camera went below the floor";
        // The player stays near the middle of the view: the shoulder offset
        // and the look-ahead frame it off-centre by a few degrees.
        ASSERT_GT(glm::dot(glm::normalize(view_forward), glm::normalize(focus - eye)), 0.94F)
            << "frame " << frame << ": the camera stopped looking at the player";
    }

    const glm::vec3 player_end = glm::vec3(r.get<Transform>(player).world[3]);
    EXPECT_LT(player_end.z, player_start.z - 2.0F) << "up walked the player forward (-Z)";
    const glm::vec3 eye(r.get<Transform>(camera).world[3]);
    // The scene's rig: 0.8 m pivot, pitch -20, distance 7 (plus up to 1.5 m
    // of run pull-back from follow_camera.lua), behind the player (+Z).
    EXPECT_GT(eye.y - player_end.y, 2.0F) << "the follow rig's height";
    EXPECT_LT(eye.y - player_end.y, 5.0F) << "the follow rig's height";
    EXPECT_GT(eye.z - player_end.z, 5.5F) << "the follow rig's distance";
    EXPECT_LT(eye.z - player_end.z, 10.0F) << "the follow rig's distance";
    for (const auto& s : runtime.statuses()) {
        EXPECT_EQ(s.state, engine::script::ScriptStatus::State::ok) << s.path << ": " << s.message;
    }
}

} // namespace
} // namespace quat::test
