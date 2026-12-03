// environment.*, world.ground_height, camera.*, asset.*, sim.*, scene.save/
// load and nav.bake against fake WorldServices; path confinement.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/physical_camera.hpp"
#include "engine/renderer/render_settings.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "remote/world_fixture.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace fs = std::filesystem;
using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;
using engine::remote::CameraPose;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

// A scratch project root, removed afterwards.
class TempRoot {
public:
    TempRoot() {
        std::random_device rd;
        path_ = fs::temp_directory_path() / ("quat_world_test_" + std::to_string(rd()));
        fs::create_directories(path_ / "assets" / "models");
    }
    ~TempRoot() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    TempRoot(const TempRoot&) = delete;
    TempRoot& operator=(const TempRoot&) = delete;
    [[nodiscard]] const fs::path& path() const { return path_; }
    void write(const std::string& relative, const std::string& text) const {
        fs::create_directories((path_ / relative).parent_path());
        std::ofstream(path_ / relative) << text;
    }

private:
    fs::path path_;
};

// No services at all (a bare engine / tests): app capabilities are unavailable.
class WorldNoServices : public quat::test::WorldCommands {
protected:
    void SetUp() override { register_commands(); }
};

TEST_F(WorldNoServices, AppCapabilitiesAreUnavailable) {
    for (const char* method : {"camera.get", "camera.frame", "asset.list_models", "sim.play",
                               "sim.stop", "nav.bake"}) {
        err(method, Json::object(), code::unavailable);
    }
    err("camera.set", {{"fov_deg", 50}}, code::unavailable);
    err("world.ground_height", {{"points", {{0, 0}}}}, code::unavailable);
    err("scene.save", {{"path", "a.json"}}, code::unavailable);
    err("scene.load", {{"path", "a.json"}}, code::unavailable);
    err("asset.spawn_model", {{"path", "assets/a.glb"}}, code::unavailable);
    err("asset.reload", {{"path", "assets/a.glb"}}, code::unavailable);
    err("environment.set", {{"clouds", {{"coverage", 0.5}}}}, code::unavailable);
    std::string fog_msg = err("environment.set", {{"fog", {{"density", 0.01}}}}, code::unavailable);
    EXPECT_TRUE(contains(fog_msg, "fog")) << fog_msg; // names the group asked for
    err("environment.set", {{"atmosphere", {{"mie_density", 2}}}}, code::unavailable);
    // Deferred methods cannot run through call() (or inside a batch).
    err("render.screenshot", Json::object(), code::unavailable);
    // The sun works on any scene; clouds report null without the service.
    const Json env = ok("environment.get");
    EXPECT_TRUE(env["sun"].is_null());
    EXPECT_TRUE(env["clouds"].is_null());
    EXPECT_TRUE(env["atmosphere"].is_null());
    EXPECT_TRUE(env["fog"].is_null());
    // Bad parameters are still reported as such first where they are checked.
    err("world.ground_height", {{"points", {{0}}}}, code::invalid_params);
}

TEST_F(WorldNoServices, EnvironmentSunRoundTrip) {
    const Json set = ok("environment.set", {{"sun", {{"azimuth_deg", 30},
                                                     {"elevation_deg", 45},
                                                     {"intensity", 3.5},
                                                     {"color", {1.0, 0.9, 0.8}}}}});
    EXPECT_NEAR(set["sun"]["azimuth_deg"].get<float>(), 30.0F, 1e-3F);
    EXPECT_NEAR(set["sun"]["elevation_deg"].get<float>(), 45.0F, 1e-3F);
    EXPECT_FLOAT_EQ(set["sun"]["intensity"].get<float>(), 3.5F);

    // The scene gained a sun whose travel direction follows the convention.
    const auto suns = reg().view<s::DirectionalLight>();
    ASSERT_EQ(suns.size(), 1U);
    const glm::vec3 d = suns.get<s::DirectionalLight>(*suns.begin()).direction;
    EXPECT_NEAR(glm::degrees(std::atan2(d.z, d.x)), 30.0F, 1e-3F);
    EXPECT_NEAR(glm::degrees(std::asin(-d.y)), 45.0F, 1e-3F);

    // Partial update keeps the other angle; a hex colour is sRGB.
    const Json moved = ok("environment.set", {{"sun", {{"elevation_deg", 10}, {"color", "#ffffff"}}}});
    EXPECT_NEAR(moved["sun"]["azimuth_deg"].get<float>(), 30.0F, 1e-3F);
    EXPECT_NEAR(moved["sun"]["elevation_deg"].get<float>(), 10.0F, 1e-3F);
    EXPECT_FLOAT_EQ(moved["sun"]["color"][1].get<float>(), 1.0F);
    EXPECT_EQ(reg().view<s::DirectionalLight>().size(), 1U); // reused, not duplicated
    EXPECT_EQ(ok("environment.get")["sun"], moved["sun"]);

    std::string msg = err("environment.set", {{"sun", {{"elevation_deg", 120}}}}, code::invalid_params);
    EXPECT_TRUE(contains(msg, "sun.elevation_deg")) << msg;
    msg = err("environment.set", {{"sun", {{"azimuth", 10}}}}, code::invalid_params);
    EXPECT_TRUE(contains(msg, "sun.azimuth: unknown field")) << msg;
    err("environment.set", {{"sun", {{"color", "red"}}}}, code::invalid_params);
}

class WorldWithServices : public quat::test::WorldCommands {
protected:
    TempRoot               root;
    CameraPose             camera{{0, 2, 10}, -90.0F, 0.0F, 60.0F};
    engine::renderer::RenderSettings settings;
    engine::renderer::CloudSettings& clouds = settings.clouds;
    bool                   playing = false;
    // Mirror the game build (no editor): the view renders through the active
    // scene camera, so camera.get reports that camera's lens and camera.set
    // writes the merged lens back into it (src/app/remote_bridge.cpp).
    bool                   through_scene_camera = false;
    // A packaged game owns its camera (app/view_owner.hpp): camera.set fails.
    bool                   view_locked = false;
    std::vector<fs::path>  saved;
    std::vector<fs::path>  loaded;
    std::vector<std::string> load_warnings; // what the next scene.load reports
    std::vector<fs::path>  spawned;
    int                    spawn_roots = 1;
    bool                   spawn_animated = false; // the first root gets an Animator (two clips)
    engine::asset::AssetManager clip_assets;
    engine::remote::TerrainStatus terrain{.generating = false,
                                          .tiles_loaded = 1,
                                          .tiles_wanted = 1,
                                          .has_bounds = true,
                                          .bounds_min = {-50.0F, -2.0F, -50.0F},
                                          .bounds_max = {50.0F, 30.0F, 50.0F}};

    // A terrain entity the runtime has generated (regenerate consumed).
    entt::entity add_terrain(const Json& position) {
        const Json made = ok("scene.create", {{"name", "ground"},
                                              {"components",
                                               {{"transform", {{"position", position}}},
                                                {"terrain", {{"tile_size", 100}}}}}});
        const entt::entity e = entity(made["id"]);
        reg().get<s::Terrain>(e).regenerate = false;
        return e;
    }

    void SetUp() override {
        services.project_root = [this] { return root.path(); };
        services.camera_get = [this] {
            CameraPose p = camera;
            if (through_scene_camera) p.lens = s::active_camera_lens(reg(), p.lens);
            return p;
        };
        services.camera_set = [this](const CameraPose& p) -> std::expected<void, engine::core::Error> {
            if (view_locked) return std::unexpected(engine::core::Error{"the game owns the view"});
            camera = p;
            camera.lens = engine::renderer::sanitized(p.lens);
            if (!through_scene_camera) return {};
            if (const entt::entity cam = s::find_active_camera(reg()); cam != entt::null) {
                reg().get<s::Camera>(cam).lens = camera.lens;
            }
            return {};
        };
        services.render_settings = &settings;
        // Terrain tiles: height lx + 2 lz above the anchor where lx >= 0.
        services.terrain_height = [](float x, float z) -> std::optional<float> {
            if (x < 0.0F) return std::nullopt;
            return x + 2.0F * z;
        };
        services.terrain_status = [this] { return terrain; };
        services.set_playing = [this](bool play) -> std::expected<bool, engine::core::Error> {
            playing = play;
            return playing;
        };
        services.playing = [this] { return playing; };
        services.save_scene = [this](const fs::path& p) -> std::expected<void, engine::core::Error> {
            saved.push_back(p);
            return {};
        };
        services.load_scene =
            [this](const fs::path& p) -> std::expected<std::vector<std::string>, engine::core::Error> {
            loaded.push_back(p);
            return load_warnings;
        };
        services.nav_bake = []() -> std::expected<std::size_t, engine::core::Error> { return 42; };
        services.spawn_model = [this](const fs::path& p)
            -> std::expected<std::vector<entt::entity>, engine::core::Error> {
            spawned.push_back(p);
            std::vector<entt::entity> roots;
            for (int i = 0; i < spawn_roots; ++i) {
                roots.push_back(scene.create_entity("node" + std::to_string(i)));
            }
            if (spawn_animated && !roots.empty()) {
                const auto clip = [&](const char* name) {
                    return clip_assets.load<engine::animation::AnimClipAsset>(
                        name, [&](const auto&) {
                            engine::animation::AnimClipAsset c;
                            c.name = name;
                            c.duration = 1.0F;
                            c.channels = {engine::animation::AnimChannel{}};
                            return c;
                        });
                };
                auto& anim = scene.registry().emplace<s::Animator>(roots.front());
                anim.clips = {clip("idle"), clip("walk")};
                anim.clip = anim.clips[0];
            }
            return roots;
        };
        register_commands();
    }
};

// R27.4: the atmosphere's medium and the height fog are environment
// groups: they round-trip, are validated whole (an out-of-range or unknown
// field is refused, named, and nothing in the request applies, including
// other groups), and null leaves a group alone.
TEST_F(WorldWithServices, AtmosphereAndFog) {
    Json env = ok("environment.get");
    ASSERT_TRUE(env["atmosphere"].is_object());
    EXPECT_FLOAT_EQ(env["atmosphere"]["mie_density"].get<float>(), 1.0F);
    EXPECT_TRUE(env["atmosphere"]["aerial_perspective"].get<bool>());
    EXPECT_FLOAT_EQ(env["fog"]["density"].get<float>(), 0.0F);

    env = ok("environment.set",
             {{"atmosphere", {{"mie_density", 3.5}, {"rayleigh_scale_height_km", 9}}},
              {"fog", {{"density", 0.002}, {"base_height_m", 300}}}});
    EXPECT_FLOAT_EQ(settings.atmosphere.mie_density, 3.5F);
    EXPECT_FLOAT_EQ(settings.atmosphere.rayleigh_scale_height_km, 9.0F);
    EXPECT_FLOAT_EQ(settings.atmosphere.ozone_density, 1.0F); // kept
    EXPECT_FLOAT_EQ(settings.fog.density, 0.002F);
    EXPECT_FLOAT_EQ(settings.fog.base_height_m, 300.0F);
    EXPECT_FLOAT_EQ(env["atmosphere"]["mie_density"].get<float>(), 3.5F);
    EXPECT_FLOAT_EQ(env["fog"]["base_height_m"].get<float>(), 300.0F);
    EXPECT_EQ(ok("environment.get")["atmosphere"], env["atmosphere"]);

    // Out of range: named, and nothing applies (not the valid clouds and
    // sun edits of the same request either).
    const engine::renderer::RenderSettings before = settings;
    const Json sun_before = ok("environment.get")["sun"];
    std::string msg = err("environment.set",
                          {{"atmosphere", {{"mie_density", 41}}},
                           {"clouds", {{"coverage", 0.9}}},
                           {"sun", {{"elevation_deg", 12}}}},
                          code::invalid_params);
    EXPECT_TRUE(contains(msg, "atmosphere.mie_density")) << msg;
    EXPECT_FLOAT_EQ(settings.atmosphere.mie_density, before.atmosphere.mie_density);
    EXPECT_FLOAT_EQ(settings.clouds.coverage, before.clouds.coverage);
    EXPECT_EQ(ok("environment.get")["sun"], sun_before);

    // Unknown field: named, nothing applied.
    msg = err("environment.set",
              {{"fog", {{"density", 0.01}, {"thickness", 3}}},
               {"atmosphere", {{"ozone_density", 2}}}},
              code::invalid_params);
    EXPECT_TRUE(contains(msg, "fog.thickness")) << msg;
    EXPECT_FLOAT_EQ(settings.fog.density, 0.002F);
    EXPECT_FLOAT_EQ(settings.atmosphere.ozone_density, 1.0F);

    // A wrong type is refused too; null is a no-op.
    err("environment.set", {{"atmosphere", {{"aerial_perspective", "yes"}}}}, code::invalid_params);
    ok("environment.set", {{"atmosphere", nullptr}, {"fog", nullptr}});
    EXPECT_FLOAT_EQ(settings.atmosphere.mie_density, 3.5F);
    EXPECT_FLOAT_EQ(settings.fog.density, 0.002F);
}

TEST_F(WorldWithServices, CloudsAndGroundHeight) {
    const Json env = ok("environment.set", {{"clouds", {{"coverage", 0.8}, {"enabled", false}}}});
    EXPECT_FLOAT_EQ(clouds.coverage, 0.8F);
    EXPECT_FALSE(clouds.enabled);
    EXPECT_FLOAT_EQ(env["clouds"]["coverage"].get<float>(), 0.8F);
    EXPECT_FLOAT_EQ(env["clouds"]["density"].get<float>(), clouds.density); // kept
    // Validation precedes every change: a bad sun leaves the clouds alone.
    err("environment.set", {{"clouds", {{"coverage", 0.1}}}, {"sun", {{"intensity", -1}}}},
        code::invalid_params);
    EXPECT_FLOAT_EQ(clouds.coverage, 0.8F);
    err("environment.set", {{"clouds", {{"coverage", 2}}}}, code::invalid_params);

    // Without terrain the query says so (instead of answering nulls).
    std::string msg = err("world.ground_height", {{"points", {{1, 2}}}}, code::not_found);
    EXPECT_TRUE(contains(msg, "no terrain")) << msg;

    add_terrain({0, 0, 0});
    const Json h = ok("world.ground_height", {{"points", {{1, 2}, {-5, 0}}}});
    EXPECT_FLOAT_EQ(h["heights"][0].get<float>(), 5.0F);
    EXPECT_TRUE(h["heights"][1].is_null());
    EXPECT_EQ(h["generating"], false);
    Json many = Json::array();
    for (int i = 0; i < 1025; ++i) many.push_back({0, 0});
    err("world.ground_height", {{"points", many}}, code::invalid_params);
}

// Issue #39: commands later in a batch see an earlier terrain move, and a
// shape edit reports the terrain as regenerating instead of stale heights.
TEST_F(WorldWithServices, GroundHeightSeesTerrainMovesInTheSameBatch) {
    add_terrain({0, 0, 0});
    const Json r = ok("scene.batch",
                      {{"commands",
                        {{{"method", "world.ground_height"}, {"params", {{"points", {{11, 0}}}}}},
                         {{"method", "scene.update"},
                          {"params",
                           {{"entity", "ground"},
                            {"components", {{"transform", {{"position", {10, 5, 0}}}}}}}}},
                         {{"method", "world.ground_height"},
                          {"params", {{"points", {{11, 0}, {9, 0}}}}}}}}});
    ASSERT_EQ(r["results"].size(), 3U) << r.dump();
    EXPECT_FLOAT_EQ(r["results"][0]["result"]["heights"][0].get<float>(), 11.0F);
    const Json& moved = r["results"][2]["result"]["heights"];
    EXPECT_FLOAT_EQ(moved[0].get<float>(), 6.0F) << "local x 1 above the new anchor (y 5)";
    EXPECT_TRUE(moved[1].is_null()) << "x 9 is now outside the tiles";

    // A parented terrain is anchored at its world position.
    const Json parent = ok("scene.create", {{"name", "island"},
                                            {"components", {{"transform", {{"position", {0, 100, 0}}}}}}});
    ok("scene.set_parent", {{"entity", "ground"}, {"parent", parent["id"]}, {"keep_world", false}});
    EXPECT_FLOAT_EQ(ok("world.ground_height", {{"points", {{11, 0}}}})["heights"][0].get<float>(),
                    106.0F);

    // A shape edit: the loaded tiles are stale until the runtime regenerates.
    ok("scene.update", {{"entity", "ground"}, {"components", {{"terrain", {{"seed", 99}}}}}});
    const Json pending = ok("world.ground_height", {{"points", {{11, 0}}}});
    EXPECT_TRUE(pending["heights"][0].is_null());
    EXPECT_EQ(pending["generating"], true);
    // ...a shading edit is not.
    reg().get<s::Terrain>(entity(ok("scene.get", {{"entity", "ground"}})["id"])).regenerate = false;
    ok("scene.update", {{"entity", "ground"}, {"components", {{"terrain", {{"snowline", 40}}}}}});
    EXPECT_EQ(ok("world.ground_height", {{"points", {{11, 0}}}})["generating"], false);
}

TEST_F(WorldWithServices, TerrainStatusReportsTilesAndBounds) {
    EXPECT_EQ(ok("terrain.status")["present"], false);
    add_terrain({10, 5, 0});
    Json st = ok("terrain.status");
    EXPECT_EQ(st["present"], true);
    EXPECT_EQ(st["streaming"], false);
    EXPECT_EQ(st["generating"], false);
    EXPECT_EQ(st["tiles_loaded"], 1);
    EXPECT_EQ(st["tiles_wanted"], 1);
    EXPECT_FLOAT_EQ(st["anchor"][1].get<float>(), 5.0F);
    EXPECT_FLOAT_EQ(st["bounds"]["min"][0].get<float>(), -40.0F) << "anchor-relative bounds";
    EXPECT_FLOAT_EQ(st["bounds"]["max"][1].get<float>(), 35.0F);

    // A streaming window still filling in.
    ok("scene.update", {{"entity", "ground"},
                        {"components", {{"terrain", {{"streaming", true}, {"stream_radius", 1}}}}}});
    terrain.tiles_wanted = 9;
    terrain.tiles_loaded = 4;
    terrain.generating = true;
    st = ok("terrain.status");
    EXPECT_EQ(st["streaming"], true);
    EXPECT_EQ(st["generating"], true);
    EXPECT_EQ(st["tiles_loaded"], 4);
    EXPECT_EQ(st["tiles_wanted"], 9);
    err("terrain.status", {{"x", 1}}, code::invalid_params);
}

TEST_F(WorldWithServices, CameraSetLookAtAndFrame) {
    Json got = ok("camera.get");
    EXPECT_FLOAT_EQ(got["fov_deg"].get<float>(), 60.0F);

    got = ok("camera.set", {{"position", {0, 0, 0}}, {"look_at", {10, 0, 0}}, {"fov_deg", 45}});
    EXPECT_NEAR(camera.yaw_deg, 0.0F, 1e-4F); // +X
    EXPECT_NEAR(camera.pitch_deg, 0.0F, 1e-4F);
    EXPECT_FLOAT_EQ(camera.fov_deg, 45.0F);
    ok("camera.set", {{"look_at", {0, 10, 10}}});
    EXPECT_NEAR(camera.yaw_deg, 90.0F, 1e-3F); // +Z
    EXPECT_NEAR(camera.pitch_deg, 45.0F, 1e-3F);
    err("camera.set", {{"look_at", {1, 1, 1}}, {"yaw_deg", 3}}, code::invalid_params);
    err("camera.set", {{"pitch_deg", 95}}, code::invalid_params);
    err("camera.set", {{"look_at", {0, 0, 0}}}, code::invalid_params); // at the camera

    // Frame a 2 m cube at (20, 1, 0): the camera ends up looking at it.
    ok("scene.create", {{"name", "target"},
                        {"components", {{"transform", {{"position", {20, 1, 0}}, {"scale", 2}}},
                                        {"primitive", {{"shape", "cube"}}}}}});
    got = ok("camera.frame", {{"entity", "target"}});
    const float yaw = glm::radians(camera.yaw_deg);
    const float pitch = glm::radians(camera.pitch_deg);
    const glm::vec3 fwd(std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw));
    const glm::vec3 to_target = glm::normalize(glm::vec3(20, 1, 0) - camera.position);
    EXPECT_GT(glm::dot(fwd, to_target), 0.999F);
    EXPECT_LE(camera.pitch_deg, -20.0F + 1e-3F);
    const float dist = glm::length(glm::vec3(20, 1, 0) - camera.position);
    EXPECT_GT(dist, std::sqrt(3.0F)); // outside the cube's bounding sphere
    EXPECT_LT(dist, 10.0F);
    ok("camera.frame"); // whole scene
    err("camera.frame", {{"entity", "missing"}}, code::not_found);
}

TEST_F(WorldWithServices, CameraSetFailsWhileTheGameOwnsTheView) {
    // The services' refusal reaches the caller as `unavailable` with its
    // message, and the view is left exactly as it was (issue #179).
    view_locked = true;
    const CameraPose before = camera;
    const std::string msg = err("camera.set", {{"position", {1, 2, 3}}}, code::unavailable);
    EXPECT_NE(msg.find("the game owns the view"), std::string::npos) << msg;
    err("camera.frame", Json::object(), code::unavailable);
    EXPECT_EQ(camera.position, before.position);
    EXPECT_EQ(camera.fov_deg, before.fov_deg);
    ok("camera.get"); // reading the view still works
}

TEST_F(WorldWithServices, CameraClipPlanesAndCuts) {
    // Derived planes by default.
    Json got = ok("camera.get");
    EXPECT_EQ(got["near_auto"], true);
    EXPECT_EQ(got["far_auto"], true);
    EXPECT_FLOAT_EQ(got["far"].get<float>(), 1000.0F);

    // Explicit planes are stored as overrides; null returns to derived.
    ok("camera.set", {{"near", 0.5}, {"far", 20000}});
    ASSERT_TRUE(camera.near_override.has_value());
    EXPECT_FLOAT_EQ(*camera.near_override, 0.5F);
    EXPECT_FLOAT_EQ(*camera.far_override, 20000.0F);
    ok("camera.set", {{"far", nullptr}});
    EXPECT_FALSE(camera.far_override.has_value());
    EXPECT_TRUE(camera.near_override.has_value()) << "an omitted plane keeps its override";
    std::string msg = err("camera.set", {{"near", 10}, {"far", 5}}, code::invalid_params);
    EXPECT_TRUE(contains(msg, "far: must be greater than near")) << msg;
    msg = err("camera.set", {{"near", 0}}, code::invalid_params);
    EXPECT_TRUE(contains(msg, "near: expected a number in [0.001, 10000]")) << msg;
    err("camera.set", {{"far", "far"}}, code::invalid_params);

    // Without `cut`, small moves are continuous motion and jumps / turns are cuts.
    camera = CameraPose{{0, 2, 10}, -90.0F, 0.0F, 60.0F};
    ok("camera.set", {{"position", {0.5, 2, 10}}, {"yaw_deg", -85}});
    EXPECT_FALSE(camera.cut);
    ok("camera.set", {{"position", {0, 2, 500}}}); // > 10% of the 1000 m far plane
    EXPECT_TRUE(camera.cut);
    ok("camera.set", {{"yaw_deg", 0}}); // 90 degree turn
    EXPECT_TRUE(camera.cut);
    // An explicit flag wins either way.
    ok("camera.set", {{"position", {0, 2, -500}}, {"cut", false}});
    EXPECT_FALSE(camera.cut);
    ok("camera.set", {{"position", {0, 2, -500.1}}, {"cut", true}});
    EXPECT_TRUE(camera.cut);
    err("camera.set", {{"cut", 1}}, code::invalid_params);
    ok("camera.frame");
    EXPECT_TRUE(camera.cut) << "framing is a cut";
}

// R20: camera.set merges the view's physical lens; bad lens values are
// rejected with the field and change nothing.
TEST_F(WorldWithServices, CameraSetMergesTheLens) {
    Json got = ok("camera.get");
    EXPECT_FLOAT_EQ(got["lens"]["aperture_f"].get<float>(), 2.8F);
    got = ok("camera.set", {{"lens", {{"focal_length_mm", 85}, {"focus_distance_m", 3}}}});
    EXPECT_FLOAT_EQ(camera.lens.focal_length_mm, 85.0F);
    EXPECT_FLOAT_EQ(camera.lens.focus_distance_m, 3.0F);
    EXPECT_FLOAT_EQ(camera.lens.aperture_f, 2.8F); // kept
    EXPECT_FLOAT_EQ(got["lens"]["focal_length_mm"].get<float>(), 85.0F);
    const std::string msg =
        err("camera.set", {{"lens", {{"aperture_f", 0.1}}}}, code::invalid_params);
    EXPECT_NE(msg.find("aperture_f"), std::string::npos) << msg;
    err("camera.set", {{"lens", {{"f_stop", 2}}}}, code::invalid_params);
    err("camera.set", {{"lens", {{"focal_length_mm", 0.01}}}}, code::invalid_params);
    err("camera.set", {{"lens", 3}}, code::invalid_params);
    EXPECT_FLOAT_EQ(camera.lens.aperture_f, 2.8F);
}

// PR #79 review: without the editor, a pose-only camera.set must not replace
// the scene camera's authored lens with the fly camera's defaults.
TEST_F(WorldWithServices, PoseOnlyCameraSetKeepsTheSceneCamerasLens) {
    through_scene_camera = true;
    const Json made = ok("scene.create",
                         {{"name", "shot"},
                          {"components",
                           {{"transform", {{"position", {0, 1, 5}}}},
                            {"camera", {{"active", true}, {"aperture_f", 1.4}, {"focus_distance_m", 3},
                                        {"focal_length_mm", 85}}}}}});
    const entt::entity cam = entity(made["id"]);
    const Json got = ok("camera.get");
    EXPECT_FLOAT_EQ(got["lens"]["aperture_f"].get<float>(), 1.4F) << "reports the rendering lens";
    ok("camera.set", {{"position", {4, 2, 8}}});
    const engine::renderer::PhysicalCamera& lens = reg().get<s::Camera>(cam).lens;
    EXPECT_FLOAT_EQ(lens.aperture_f, 1.4F);
    EXPECT_FLOAT_EQ(lens.focus_distance_m, 3.0F);
    EXPECT_FLOAT_EQ(lens.focal_length_mm, 85.0F);
    // A lens edit still merges into the scene camera's lens.
    ok("camera.set", {{"lens", {{"aperture_f", 2.8}}}});
    EXPECT_FLOAT_EQ(reg().get<s::Camera>(cam).lens.aperture_f, 2.8F);
    EXPECT_FLOAT_EQ(reg().get<s::Camera>(cam).lens.focus_distance_m, 3.0F);
}

// R20: a look LUT set over render.settings.set must be a valid .cube inside
// the project; the parser's error comes back and nothing changes.
TEST_F(WorldWithServices, LookLutIsValidatedOnSet) {
    fs::create_directories(root.path() / "luts");
    {
        std::ofstream good(root.path() / "luts" / "id.cube");
        good << "LUT_3D_SIZE 2\n0 0 0\n1 0 0\n0 1 0\n1 1 0\n0 0 1\n1 0 1\n0 1 1\n1 1 1\n";
        std::ofstream bad(root.path() / "luts" / "bad.cube");
        bad << "LUT_3D_SIZE 2\n0 0 0\n";
    }
    ok("render.settings.set", {{"grading", {{"lut", "luts/id.cube"}}}});
    EXPECT_EQ(settings.grading.lut, "luts/id.cube");
    std::string msg = err("render.settings.set",
                          {{"grading", {{"lut", "luts/bad.cube"}, {"contrast", 1.5}}}},
                          code::invalid_params);
    EXPECT_TRUE(contains(msg, "grading.lut") && contains(msg, "expected 8")) << msg;
    msg = err("render.settings.set", {{"grading", {{"lut", "luts/missing.cube"}}}},
              code::invalid_params);
    EXPECT_TRUE(contains(msg, "missing.cube")) << msg;
    err("render.settings.set", {{"grading", {{"lut", "../outside.cube"}}}}, code::invalid_params);
    EXPECT_EQ(settings.grading.lut, "luts/id.cube");
    EXPECT_FLOAT_EQ(settings.grading.contrast, 1.0F); // the failed call changed nothing
    ok("render.settings.set", {{"grading", {{"lut", ""}}}});
    EXPECT_EQ(settings.grading.lut, "");
}

TEST_F(WorldWithServices, PathsAreConfinedToTheProjectRoot) {
    for (const char* bad : {"../outside.json", "/etc/passwd.json", "a/../../x.json", "", "."}) {
        const std::string msg = err("scene.save", {{"path", bad}}, code::invalid_params);
        EXPECT_FALSE(msg.empty()) << bad;
    }
    EXPECT_TRUE(saved.empty());
    err("scene.save", {{"path", "scenes/level.txt"}}, code::invalid_params); // not .json

    EXPECT_EQ(ok("scene.save", {{"path", "scenes/./level.json"}})["path"], "scenes/level.json");
    ASSERT_EQ(saved.size(), 1U);
    EXPECT_EQ(saved[0], root.path() / "scenes/level.json");

    // Existing non-scene JSON is never overwritten; existing scenes are.
    root.write("vcpkg.json", R"({"name": "x"})");
    root.write("scenes/old.json", R"({"version": 2, "entities": []})");
    EXPECT_TRUE(contains(err("scene.save", {{"path", "vcpkg.json"}}, code::invalid_params),
                         "not a scene file"));
    ok("scene.save", {{"path", "scenes/old.json"}});

    err("scene.load", {{"path", "scenes/missing.json"}}, code::not_found);
    const Json clean = ok("scene.load", {{"path", "scenes/old.json"}});
    EXPECT_EQ(clean["path"], "scenes/old.json");
    EXPECT_FALSE(clean.contains("warnings")) << clean.dump();
    ASSERT_EQ(loaded.size(), 1U);
    // #363: references the load refused (an asset outside the project) come
    // back with the result, so the client can fix the file.
    load_warnings = {"entities[0] 'Crate' mesh.gltf: '../x.gltf': the path escapes the project root"};
    const Json warned = ok("scene.load", {{"path", "scenes/old.json"}});
    ASSERT_TRUE(warned.contains("warnings")) << warned.dump();
    EXPECT_EQ(warned["warnings"], Json(load_warnings));
    load_warnings.clear();
    err("scene.load", {{"path", "../../etc/hosts"}}, code::invalid_params);

    // Symlinks may not lead out of the project either.
    std::error_code ec;
    fs::create_directory_symlink(fs::temp_directory_path(), root.path() / "escape", ec);
    if (!ec) err("scene.save", {{"path", "escape/x.json"}}, code::invalid_params);
}

TEST(ConfineToRoot, RejectsEscapes) {
    const fs::path root = fs::temp_directory_path();
    EXPECT_OK(engine::remote::confine_to_root(root, "a/b.json"));
    EXPECT_OK(engine::remote::confine_to_root(root, "a/../b.json"));
    EXPECT_ERR(engine::remote::confine_to_root(root, ".."));
    EXPECT_ERR(engine::remote::confine_to_root(root, "../x"));
    EXPECT_ERR(engine::remote::confine_to_root(root, "a/../../x"));
    EXPECT_ERR(engine::remote::confine_to_root(root, "/abs"));
    EXPECT_ERR(engine::remote::confine_to_root(root, ""));
    EXPECT_ERR(engine::remote::confine_to_root(root, std::string("a\0b", 3)));
    const auto ok = engine::remote::confine_to_root(root, "x/./y.json");
    ASSERT_OK(ok);
    EXPECT_EQ(*ok, root / "x/y.json");
}

TEST_F(WorldWithServices, ModelsSpawnAndGroup) {
    root.write("assets/models/tree.glb", "glb");
    root.write("assets/models/sub/House.GLTF", "{}");
    root.write("assets/models/readme.txt", "x");
    const Json models = ok("asset.list_models");
    EXPECT_EQ(models["models"],
              Json::array({"assets/models/sub/House.GLTF", "assets/models/tree.glb"}));

    // One root: name and components apply to it directly.
    Json r = ok("asset.spawn_model",
                {{"path", "assets/models/tree.glb"},
                 {"name", "oak"},
                 {"components", {{"transform", {{"position", {3, 0, 4}}}}}}});
    ASSERT_EQ(r["roots"].size(), 1U);
    EXPECT_EQ(spawned.back(), root.path() / "assets/models/tree.glb");
    const entt::entity oak = entity(r["roots"][0]);
    EXPECT_EQ(reg().get<s::Name>(oak).value, "oak");
    EXPECT_FLOAT_EQ(reg().get<s::Transform>(oak).world[3].z, 4.0F);

    // Several roots + a name: grouped under one entity.
    spawn_roots = 3;
    r = ok("asset.spawn_model", {{"path", "assets/models/sub/House.GLTF"}, {"name", "house"}});
    ASSERT_EQ(r["roots"].size(), 1U);
    const Json group = ok("scene.get", {{"entity", r["roots"][0]}});
    EXPECT_EQ(group["name"], "house");
    EXPECT_EQ(group["children"].size(), 3U);
    // ... and without any of them, the roots are returned as they are.
    r = ok("asset.spawn_model", {{"path", "assets/models/tree.glb"}});
    EXPECT_EQ(r["roots"].size(), 3U);

    // An animated model names its animator entity and clips (#302).
    spawn_roots = 1;
    spawn_animated = true;
    r = ok("asset.spawn_model", {{"path", "assets/models/tree.glb"}});
    ASSERT_EQ(r["roots"].size(), 1U);
    EXPECT_EQ(r["animator"], r["roots"][0]) << r.dump();
    EXPECT_EQ(r["clips"], Json::array({"idle", "walk"})) << r.dump();
    spawn_animated = false;
    EXPECT_FALSE(ok("asset.spawn_model", {{"path", "assets/models/tree.glb"}}).contains("animator"));

    const std::size_t calls = spawned.size();
    err("asset.spawn_model", {{"path", "assets/models/readme.txt"}}, code::invalid_params);
    err("asset.spawn_model", {{"path", "assets/models/none.glb"}}, code::not_found);
    err("asset.spawn_model", {{"path", "../x.glb"}}, code::invalid_params);
    err("asset.spawn_model",
        {{"path", "assets/models/tree.glb"}, {"components", {{"primitive", {{"shape", "blob"}}}}}},
        code::invalid_params);
    EXPECT_EQ(spawned.size(), calls); // nothing loaded for rejected requests
}

// asset.reload (#305): confined like asset.spawn_model, then the service.
TEST_F(WorldWithServices, ModelsReload) {
    std::vector<fs::path> reloaded;
    services.reload_model = [&](const fs::path& p) {
        reloaded.push_back(p);
        return std::size_t{4};
    };
    register_commands();
    root.write("assets/models/tree.glb", "glb");
    EXPECT_EQ(ok("asset.reload", {{"path", "assets/models/tree.glb"}}),
              (Json{{"path", "assets/models/tree.glb"}, {"dropped", 4}}));
    ASSERT_EQ(reloaded.size(), 1U);
    EXPECT_EQ(reloaded[0].filename(), "tree.glb");
    err("asset.reload", {{"path", "../x.glb"}}, code::invalid_params);
    err("asset.reload", {{"path", "assets/models/readme.txt"}}, code::invalid_params);
    err("asset.reload", Json::object(), code::invalid_params);
    EXPECT_EQ(reloaded.size(), 1U);
}

TEST_F(WorldWithServices, PlayStopAndNavBake) {
    EXPECT_EQ(ok("sim.play")["playing"], true);
    EXPECT_TRUE(playing);
    EXPECT_EQ(ok("sim.stop")["playing"], false);
    EXPECT_EQ(ok("nav.bake")["polygons"], 42);
    err("sim.play", {{"now", true}}, code::invalid_params);
}

// G7 review: the non-editor game plays a QUAT_SCENE from the first frame; a
// scene file read or written mid-play would mix simulated state, the play
// session's bodies and script instances with the authored scene.
TEST_F(WorldWithServices, SceneFilesWaitForStop) {
    root.write("scenes/a.json", R"({"version": 2, "entities": []})");
    ok("sim.play");
    EXPECT_TRUE(contains(err("scene.load", {{"path", "scenes/a.json"}}, code::failed), "sim.stop"));
    EXPECT_TRUE(contains(err("scene.save", {{"path", "scenes/a.json"}}, code::failed), "sim.stop"));
    EXPECT_TRUE(loaded.empty() && saved.empty()) << "nothing reached the application";
    ok("sim.stop");
    ok("scene.load", {{"path", "scenes/a.json"}});
    ok("scene.save", {{"path", "scenes/a.json"}});
    EXPECT_EQ(loaded.size(), 1U);
    EXPECT_EQ(saved.size(), 1U);
}

TEST_F(WorldWithServices, ServiceFailuresAreReported) {
    services = {}; // re-register with failing services
    services.project_root = [this] { return root.path(); };
    services.set_playing = [](bool) -> std::expected<bool, engine::core::Error> {
        return std::unexpected(engine::core::Error{"no physics in this mode"});
    };
    services.nav_bake = []() -> std::expected<std::size_t, engine::core::Error> {
        return std::unexpected(engine::core::Error{"nothing walkable"});
    };
    register_commands();
    EXPECT_TRUE(contains(err("sim.play", Json::object(), code::failed), "no physics"));
    EXPECT_TRUE(contains(err("nav.bake", Json::object(), code::failed), "nothing walkable"));
    err("camera.get", Json::object(), code::unavailable);
}

} // namespace
