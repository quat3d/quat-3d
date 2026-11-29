// terrain.get / terrain.set (R26.1) against a real Scene.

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
