// camera.follow.* and camera.active.* world commands (G15.2): attach and
// drive a follow rig, choose the game camera and look through it.

#include <cmath>
#include <optional>

#include <glm/gtc/matrix_transform.hpp>

#include "engine/scene/follow_rig.hpp"
#include "world_fixture.hpp"

namespace quat::test {
namespace {

namespace rc = engine::remote::rpc_code;
using engine::scene::Camera;
using engine::scene::FollowRig;
using engine::scene::Transform;

class WorldCameraFollow : public WorldCommands {
protected:
    entt::entity player = entt::null;
    entt::entity camera = entt::null;

    void SetUp() override {
        player = scene.create_entity("Player");
        reg().get<Transform>(player).local = glm::translate(glm::mat4(1.0F), glm::vec3(4.0F, 0.0F, -2.0F));
        camera = scene.create_entity("Camera");
        reg().emplace<Camera>(camera).is_active = false;
        register_commands();
    }
};

TEST_F(WorldCameraFollow, AttachGetAndCut) {
    EXPECT_NE(err("camera.follow.get", Json::object(), rc::not_found).find("follow_rig"), std::string::npos);

    // Attaching: a rig is added to the named camera, following by name.
    Json out = ok("camera.follow.set", {{"entity", "Camera"},
                                        {"target", "Player"},
                                        {"yaw_deg", -90},
                                        {"pitch_deg", 0},
                                        {"distance", 5},
                                        {"pivot_offset", {0, 1.5, 0}},
                                        {"immediate", true},
                                        {"input", {{"orbit", "look_x"}}}});
    EXPECT_EQ(entity(out["entity"]), camera);
    EXPECT_EQ(out["follow_rig"]["target"], "Player");
    EXPECT_EQ(entity(out["follow_rig"]["target_entity"]), player);
    EXPECT_EQ(out["follow_rig_input"]["orbit"], "look_x");
    ASSERT_TRUE(out["follow_rig"].contains("current")) << "immediate cuts to the pose";
    // The camera is placed at once: 5 m behind (+Z of) the pivot.
    const glm::vec3 eye(reg().get<Transform>(camera).world[3]);
    EXPECT_NEAR(glm::length(eye - glm::vec3(4.0F, 1.5F, 3.0F)), 0.0F, 1e-3F);

    // Found without naming it (the only rig), and settings round-trip.
    out = ok("camera.follow.get");
    EXPECT_EQ(entity(out["entity"]), camera);
    EXPECT_FLOAT_EQ(out["follow_rig"]["distance"].get<float>(), 5.0F);

    EXPECT_NE(err("camera.follow.set", {{"pitch_deg", 200}}, rc::invalid_params).find("pitch_deg"),
              std::string::npos);
    EXPECT_NE(err("camera.follow.set", {{"target", "Camera"}}, rc::invalid_params).find("its own"),
              std::string::npos);
    EXPECT_NE(err("camera.follow.set", {{"zoom", 2}}, rc::invalid_params).find("unknown field"),
              std::string::npos);
    EXPECT_NE(err("camera.follow.set", {{"input", {{"orbit", 3}}}}, rc::invalid_params).find("orbit"),
              std::string::npos);
    err("camera.follow.set", {{"immediate", 1}}, rc::invalid_params);
}

TEST_F(WorldCameraFollow, ActiveCameraWithoutTheEditor) {
    // No game-camera service (a test or a bare endpoint): the active camera
    // can still be chosen; the view cannot be switched.
    Json out = ok("camera.active.get");
    EXPECT_TRUE(out["entity"].is_null());
    out = ok("camera.active.set", {{"entity", "Camera"}});
    EXPECT_EQ(entity(out["entity"]), camera);
    EXPECT_EQ(out["name"], "Camera");
    EXPECT_TRUE(reg().get<Camera>(camera).is_active);
    err("camera.active.set", {{"view", true}}, rc::unavailable);
    EXPECT_NE(err("camera.active.set", {{"entity", "Player"}}, rc::invalid_params).find("no camera component"),
              std::string::npos);
    EXPECT_TRUE(reg().get<Camera>(camera).is_active) << "a failed choice changes nothing";
    err("camera.active.set", Json::object(), rc::invalid_params);
    err("camera.active.set", {{"view", "yes"}}, rc::invalid_params);
}

TEST_F(WorldCameraFollow, ActiveCameraAndGameView) {
    // The application's service: one path for the camera and the view flag.
    bool view = false;
    services.choose_game_camera = [&](std::optional<entt::entity> cam,
                                      std::optional<bool> v) -> std::expected<void, engine::core::Error> {
        if (cam) {
            if (auto ok = engine::scene::set_active_camera(reg(), *cam); !ok) return ok;
        }
        if (v) view = *v;
        return {};
    };
    services.game_camera_state = [&] {
        return engine::remote::GameCameraState{
            .view = view, .viewing = view && engine::scene::find_active_camera(reg()) != entt::null};
    };
    register_commands();
    Json out = ok("camera.active.set", {{"entity", "Camera"}, {"view", true}});
    EXPECT_TRUE(view);
    EXPECT_EQ(out["view"], true);
    EXPECT_EQ(out["viewing"], true);
    out = ok("camera.active.set", {{"view", false}});
    EXPECT_EQ(out["viewing"], false);
    EXPECT_EQ(entity(out["entity"]), camera) << "the active camera stays";
}

} // namespace
} // namespace quat::test
