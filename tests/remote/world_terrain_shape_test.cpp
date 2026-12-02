// terrain.get / terrain.set (R27.1) against a real Scene.

#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "engine/scene/components.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;
namespace t = engine::terrain;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class WorldTerrainShape : public quat::test::WorldCommands {
protected:
    void SetUp() override { register_commands(); }

    entt::entity add_terrain() {
        const entt::entity e = reg().create();
        reg().emplace<s::Terrain>(e);
        reg().get<s::Terrain>(e).regenerate = false;
        return e;
    }
};

TEST_F(WorldTerrainShape, GetWithoutTerrain) {
    EXPECT_FALSE(ok("terrain.get")["present"].get<bool>());
    err("terrain.set", {{"fields", {{"relief", 2000}}}}, code::not_found);
}

TEST_F(WorldTerrainShape, SetSwitchesToVistaAndRegenerates) {
    const entt::entity e = add_terrain();
    Json r = ok("terrain.get");
    EXPECT_TRUE(r["present"].get<bool>());
    EXPECT_EQ(r["terrain"]["synthesis"], "classic");

    r = ok("terrain.set", {{"fields", {{"synthesis", "vista"},
                                       {"relief", 2800},
                                       {"ridge_sharpness", 0.8},
                                       {"world_seed", 11},
                                       {"erosion_steps", 150},
                                       {"erosion_rate", 0.4}}}});
    EXPECT_EQ(entity(r["entity"]), e);
    EXPECT_TRUE(r["regenerating"].get<bool>());
    const t::TerrainParams& p = reg().get<s::Terrain>(e).params;
    EXPECT_EQ(p.synthesis, t::Synthesis::vista);
    EXPECT_FLOAT_EQ(p.vista.relief_m, 2800.0F);
    EXPECT_EQ(p.vista.world_seed, 11U);
    EXPECT_EQ(p.grid.iterations, 150U);
    EXPECT_FLOAT_EQ(r["terrain"]["ridge_sharpness"].get<float>(), 0.8F);
}

TEST_F(WorldTerrainShape, SetRejectsBadFieldsPreciselyAndChangesNothing) {
    const entt::entity e = add_terrain();
    ok("terrain.set", {{"fields", {{"synthesis", "vista"}}}});
    const t::TerrainParams before = reg().get<s::Terrain>(e).params;

    std::string m = err("terrain.set", {{"fields", {{"relief", 99999}}}}, code::invalid_params);
    EXPECT_TRUE(contains(m, "relief")) << m;
    m = err("terrain.set", {{"fields", {{"world_resolution", 512}}}}, code::invalid_params);
    EXPECT_TRUE(contains(m, "odd")) << m;
    m = err("terrain.set", {{"fields", {{"ridge_sharpness", "sharp"}}}}, code::invalid_params);
    EXPECT_TRUE(contains(m, "ridge_sharpness")) << m;
    m = err("terrain.set", {{"fields", {{"relief_m", 10}}}}, code::invalid_params);
    EXPECT_TRUE(contains(m, "relief_m")) << m; // unknown field
    err("terrain.set", {{"fields", Json::object()}}, code::invalid_params);
    err("terrain.set", {{"relief", 10}}, code::invalid_params); // not under `fields`

    EXPECT_TRUE(t::same_shape(before, reg().get<s::Terrain>(e).params));
}

} // namespace

// Project texture sets (#295): terrain.set refuses a folder that is not in
// the project, or whose maps are neither cooked nor valid, and changes
// nothing; terrain.texture_sets lists the project's sets.
class WorldTerrainTextureSets : public WorldTerrainShape {
protected:
    std::filesystem::path root;
    void SetUp() override {
        root = std::filesystem::temp_directory_path() /
               ("quat_remote_sets_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "assets/ground/moss");
        services.project_root = [this] { return root; };
        register_commands();
    }
    void TearDown() override { std::filesystem::remove_all(root); }
    void touch(const char* name, const char* text = "x") const {
        std::ofstream(root / "assets/ground/moss" / name) << text;
    }
};

TEST_F(WorldTerrainTextureSets, SetChecksTheFolderAndListsIt) {
    const entt::entity e = add_terrain();
    const auto layer = [](const char* tex) {
        return Json{{"fields", {{"material", {{"layers", {Json::object(), {{"texture", tex}}}}}}}}};
    };
    std::string m = err("terrain.set", layer("assets/ground/gone"), code::invalid_params);
    EXPECT_TRUE(contains(m, "material.layers[1].texture")) << m;
    EXPECT_TRUE(contains(m, "no folder 'assets/ground/gone'")) << m;
    m = err("terrain.set", layer("assets/ground/moss"), code::invalid_params);
    EXPECT_TRUE(contains(m, "no albedo map")) << m;
    EXPECT_EQ(reg().get<s::Terrain>(e).material.layers[1].texture_set,
              t::default_terrain_material().layers[1].texture_set);

    touch("moss_diff_1k.jpg");
    touch("moss_nor_gl_1k.jpg");
    touch("terrain_set.json", "{}");
    ok("terrain.set", layer("assets/ground/moss")); // uncooked but valid
    EXPECT_EQ(reg().get<s::Terrain>(e).material.layers[1].texture_set, "assets/ground/moss");

    Json r = ok("terrain.texture_sets");
    EXPECT_EQ(r["builtin"][0], "grass");
    ASSERT_EQ(r["project"].size(), 1U);
    EXPECT_EQ(r["project"][0]["name"], "assets/ground/moss");
    EXPECT_EQ(r["project"][0]["state"], "uncooked");
}
