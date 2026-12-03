// G15.2: the Lua `camera` table (camera.active / camera.set_active) and a
// follow rig's on_camera hook, run through the follow rig system as the
// application does (src/app/follow_rigs.cpp).

#include <cmath>

#include "engine/scene/follow_rig.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using namespace engine::scene;

constexpr entt::entity k_none = entt::null;

TEST_F(ScriptTest, CameraSetActiveChoosesTheGameCamera) {
    write("director.lua", R"(
        function on_start(self)
            print("before", camera.active() == nil)
            local close = scene.find("Close")
            camera.set_active(close)
            print("after", camera.active() == close)
            local ok, err = pcall(camera.set_active, scene.find("Lamp"))
            print("lamp", ok, err)
        end
    )");
    auto& r = scene.registry();
    const entt::entity wide = scene.create_entity("Wide");
    r.emplace<Camera>(wide).is_active = false;
    const entt::entity close = scene.create_entity("Close");
    r.emplace<Camera>(close).is_active = false;
    (void)scene.create_entity("Lamp");
    (void)scripted("director", "director.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "before\ttrue")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "after\ttrue"));
    EXPECT_TRUE(has_line(log, "lamp\tfalse\tcamera.set_active: the entity has no camera component"));
    EXPECT_EQ(find_active_camera(r), close);
    EXPECT_FALSE(r.get<Camera>(wide).is_active);

    // Exactly one stays active when another is chosen.
    r.get<Camera>(wide).is_active = true;
    ASSERT_TRUE(set_active_camera(r, close).has_value());
    EXPECT_FALSE(r.get<Camera>(wide).is_active);
    EXPECT_FALSE(set_active_camera(r, k_none).has_value());
}

struct HookedRig {
    entt::entity camera = entt::null;
    entt::entity player = entt::null;
};

[[nodiscard]] HookedRig follow_scene(Scene& scene) {
    auto& r = scene.registry();
    HookedRig h;
    h.player = scene.create_entity("Player");
    h.camera = scene.create_entity("Camera");
    r.emplace<Camera>(h.camera);
    FollowRig rig;
    rig.target_name = "Player";
    rig.yaw_deg = -90.0F;
    rig.pitch_deg = 0.0F;
    rig.distance = 6.0F;
    rig.pivot_offset = glm::vec3(0.0F, 1.5F, 0.0F);
    r.emplace<FollowRig>(h.camera, rig);
    r.emplace<Script>(h.camera).path = "cam.lua";
    transform_system(r);
    return h;
}

void run_rigs(engine::script::ScriptRuntime& rt, Scene& scene, float dt) {
    FollowEnvironment env;
    env.hook = [&rt](entt::entity cam, float hook_dt, FollowPose& pose) {
        (void)rt.camera_hook(cam, hook_dt, pose);
    };
    follow_rig_system(scene.registry(), dt, env);
}

TEST_F(ScriptTest, OnCameraAdjustsTheSolvedPose) {
    // Aim zoom and a shoulder, every frame on the solved pose; the pose
    // object is the same one each call (no allocation per frame).
    write("cam.lua", R"(
        local Cam = {}
        local aiming = true
        function Cam:on_camera(dt, pose)
            if self.last and self.last ~= pose then print("new pose object") end
            self.last = pose
            self.calls = (self.calls or 0) + 1
            if aiming then
                pose.distance = pose.distance * 0.5
                pose.shoulder = 0.75
            end
            pose.pivot = pose.pivot + vec3(0, 0.25, 0)
            if self.calls == 3 then
                print("seen", string.format("%.2f %.1f %.1f", dt, pose.yaw, pose.pitch))
            end
        end
        return Cam
    )");
    const HookedRig h = follow_scene(scene);
    auto& rt = start();
    frames(); // starts the instance
    for (int i = 0; i < 3; ++i) run_rigs(rt, scene, 1.0F / 60.0F);
    const auto log = script_log();
    EXPECT_FALSE(has_line(log, "new pose object")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "seen\t0.02 -90.0 0.0")) << ::testing::PrintToString(log);

    const glm::vec3 eye(scene.registry().get<Transform>(h.camera).world[3]);
    // Distance 6 halved, 0.75 m to the camera's right (+X looking along -Z),
    // pivot raised 0.25 m.
    EXPECT_NEAR(eye.x, 0.75F, 1e-4F);
    EXPECT_NEAR(eye.y, 1.75F, 1e-4F);
    EXPECT_NEAR(eye.z, 3.0F, 1e-4F);
    // The springs never saw the script's edits.
    const FollowRig& rig = scene.registry().get<FollowRig>(h.camera);
    EXPECT_NEAR(std::exp(rig.state.log_distance), 6.0F, 1e-4F);
    EXPECT_NEAR(rig.state.shoulder, 0.0F, 1e-6F);
}

TEST_F(ScriptTest, OnCameraErrorDisablesOnlyTheHook) {
    write("cam.lua", R"(
        function on_camera(self, dt, pose)
            pose.distance = 2
            error("boom")
        end
    )");
    const HookedRig h = follow_scene(scene);
    auto& rt = start();
    frames();
    run_rigs(rt, scene, 1.0F / 60.0F);
    EXPECT_TRUE(has_line(script_log(), "on_camera: "));
    // A failed hook leaves the rig's own pose: 6 m behind the pivot.
    const glm::vec3 eye(scene.registry().get<Transform>(h.camera).world[3]);
    EXPECT_NEAR(eye.z, 6.0F, 1e-4F);
    FollowPose pose;
    EXPECT_FALSE(rt.camera_hook(h.camera, 0.0F, pose)) << "the instance is stopped";
}

TEST_F(ScriptTest, CameraHookWithoutASessionOrCallbackIsANoOp) {
    write("cam.lua", "return {}");
    const HookedRig h = follow_scene(scene);
    engine::script::ScriptRuntime idle(engine::script::ScriptRuntime::Options{engine::core::ConfinedRoot{dir.path(), {}}, {}, false});
    FollowPose pose;
    pose.distance = 4.0F;
    EXPECT_FALSE(idle.camera_hook(h.camera, 0.1F, pose));
    auto& rt = start();
    frames();
    EXPECT_FALSE(rt.camera_hook(h.camera, 0.1F, pose));
    EXPECT_FLOAT_EQ(pose.distance, 4.0F);
}

} // namespace
} // namespace quat::test
