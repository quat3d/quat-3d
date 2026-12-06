// biome.preview (ROADMAP R14.4): counts and sample placements from the CPU
// reference over the resident tiles, the region / recipe filters, the work
// bound and parameter errors.

#include <string>
#include <vector>

#include "engine/scene/biome_place.hpp"
#include "engine/terrain/heightmap.hpp"
#include "world_fixture.hpp"

namespace quat::test {
namespace {

namespace rc = engine::remote::rpc_code;
namespace s = engine::scene;

class WorldBiome : public WorldCommands {
protected:
    engine::terrain::Heightmap map;

    void SetUp() override {
        map.resolution = 65;
        map.tile_size_m = 64.0F;
        map.heights.assign(65U * 65U, 0.0F);
        for (std::uint32_t z = 0; z < 65; ++z) {
            for (std::uint32_t x = 0; x < 65; ++x) map.heights[z * 65 + x] = static_cast<float>(x); // rises to +X
        }
        services.terrain_tiles = [this] {
            // Two tiles side by side, the anchor 100 m up.
            return std::vector<s::BiomeGround>{{&map, glm::vec3(-64.0F, 100.0F, 0.0F)},
                                               {&map, glm::vec3(0.0F, 100.0F, 0.0F)}};
        };
        register_commands();
    }

    Json make_biome() {
        return ok("scene.create",
                  {{"name", "forest"},
                   {"components",
                    {{"biome",
                      {{"seed", 3},
                       {"recipes",
                        {{{"name", "low"}, {"density", 0.1}, {"height", {100, 130}}},
                         {{"name", "high"}, {"density", 0.1}, {"height", {130, 200}}}}}}}}}})["id"];
    }
};

TEST_F(WorldBiome, CountsMatchTheReferenceAndFiltersApply) {
    const Json id = make_biome();
    Json out = ok("biome.preview", {{"samples", 8}});
    EXPECT_EQ(out["entity"], id);
    EXPECT_EQ(out["tiles"], 2);
    EXPECT_DOUBLE_EQ(out["area_m2"].get<double>(), 2.0 * 64.0 * 64.0);
    ASSERT_EQ(out["recipes"].size(), 2U);
    const auto low = out["recipes"][0]["kept"].get<std::uint64_t>();
    const auto high = out["recipes"][1]["kept"].get<std::uint64_t>();
    EXPECT_GT(low, 50U);
    EXPECT_GT(high, 50U);
    EXPECT_EQ(out["kept"].get<std::uint64_t>(), low + high);
    EXPECT_EQ(out["recipes"][0]["suppressed"], 0); // no clearance set
    EXPECT_EQ(out["recipes"][0]["pending"], 0);
    ASSERT_EQ(out["samples"].size(), 8U);
    for (const Json& p : out["samples"]) {
        const float y = p["position"][1].get<float>();
        EXPECT_GE(y, 100.0F); // world heights: the anchor is added
        EXPECT_LE(y, 164.0F);
        EXPECT_EQ(p["rotation"].size(), 4U);
    }

    // One recipe by name, by index; a region (half-open, so the two halves
    // partition the tiles exactly).
    out = ok("biome.preview", {{"recipe", "high"}});
    ASSERT_EQ(out["recipes"].size(), 1U);
    EXPECT_EQ(out["recipes"][0]["name"], "high");
    EXPECT_EQ(out["recipes"][0]["kept"], high);
    const auto west = ok("biome.preview", {{"recipe", 0}, {"region", {{"min", {-64, 0}}, {"max", {0, 64}}}}});
    const auto east = ok("biome.preview", {{"recipe", 0}, {"region", {{"min", {0, -10}}, {"max", {70, 70}}}}});
    EXPECT_DOUBLE_EQ(west["area_m2"].get<double>(), 64.0 * 64.0);
    EXPECT_GT(west["recipes"][0]["kept"].get<std::uint64_t>(), 0U);
    EXPECT_EQ(west["recipes"][0]["kept"].get<std::uint64_t>() + east["recipes"][0]["kept"].get<std::uint64_t>(), low);
    for (const Json& p : west["samples"]) EXPECT_LT(p["position"][0].get<float>(), 0.0F);
}

TEST_F(WorldBiome, ErrorsNameTheField) {
    EXPECT_NE(err("biome.preview", Json::object(), rc::not_found).find("no entity has a biome"), std::string::npos);
    const Json id = make_biome();
    EXPECT_NE(err("biome.preview", {{"recipe", "pines"}}, rc::invalid_params).find("recipe: expected an index below 2"),
              std::string::npos);
    EXPECT_NE(err("biome.preview", {{"recipe", 5}}, rc::invalid_params).find("(low, high)"), std::string::npos);
    EXPECT_NE(err("biome.preview", {{"region", {{"min", {1, 1}}, {"max", {0, 2}}}}}, rc::invalid_params)
                  .find("region: expected {min: [x, z], max: [x, z]}"),
              std::string::npos);
    EXPECT_NE(err("biome.preview", {{"samples", 10000}}, rc::invalid_params).find("samples"), std::string::npos);
    // Too much work for one request: 10 per m² over two 1 km tiles.
    ok("scene.update", {{"entity", id}, {"components", {{"biome", {{"recipes", {{{"density", 10}}}}}}}}});
    map.tile_size_m = 1000.0F;
    EXPECT_NE(err("biome.preview", Json::object(), rc::invalid_params).find("pass a smaller region, or one recipe"),
              std::string::npos);
    // A small region (inside the west tile only; the enlarged test tiles
    // overlap) runs: about 10 x 100 m² candidates.
    EXPECT_NEAR(ok("biome.preview", {{"region", {{"min", {-60, 0}}, {"max", {-50, 10}}}}})["recipes"][0]["candidates"]
                    .get<double>(),
                1000.0, 100.0);
}

class WorldBiomeStatus : public WorldCommands {};

TEST_F(WorldBiomeStatus, UnavailableWithoutARenderer) {
    register_commands();
    EXPECT_NE(err("biome.status", Json::object(), rc::unavailable).find("GPU biome placement"), std::string::npos);
}

TEST_F(WorldBiomeStatus, ReportsTheGpuPlacement) {
    services.biome_status = [] {
        engine::remote::BiomeRuntimeStatus s;
        s.active = true;
        s.jobs = 12;
        s.placed = 10;
        s.instances = 4321;
        s.chunks = 7;
        s.budget_chunks = 2048;
        s.chunk_instances = 1024;
        s.arena_capacity = 524288;
        s.arena_limit = 1198080;
        s.arena_used = 9000;
        s.arena_waiting = 1;
        s.unresolved = 2;
        s.wind_records = 70000;
        s.wind_dropped = 1;
        return s;
    };
    register_commands();
    const Json out = ok("biome.status");
    EXPECT_EQ(out["active"], true);
    EXPECT_EQ(out["jobs"], 12);
    EXPECT_EQ(out["placed"], 10);
    EXPECT_EQ(out["instances"], 4321);
    EXPECT_EQ(out["budget_chunks"], 2048);
    EXPECT_EQ(out["arena_capacity"], 524288);
    EXPECT_EQ(out["arena_limit"], 1198080);
    EXPECT_FALSE(out.contains("arena_error"));
    EXPECT_EQ(out["arena_used"], 9000);
    EXPECT_EQ(out["arena_waiting"], 1);
    EXPECT_EQ(out["unresolved"], 2);
    EXPECT_EQ(out["wind_records"], 70000);
    EXPECT_EQ(out["wind_dropped"], 1);
    EXPECT_NE(err("biome.status", {{"verbose", true}}, rc::invalid_params).find("verbose"), std::string::npos);
}

} // namespace
} // namespace quat::test
