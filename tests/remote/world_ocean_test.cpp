// ocean.get / ocean.set / ocean.height (ROADMAP R16.1).

#include <cmath>
#include <string>

#include <gtest/gtest.h>

#include "engine/scene/ocean.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class OceanCommands : public quat::test::WorldCommands {
protected:
    void SetUp() override { register_commands(); }
};

TEST_F(OceanCommands, GetWithoutAnOceanReportsTheDefaults) {
    const Json g = ok("ocean.get");
    EXPECT_EQ(g["in_scene"], false);
    EXPECT_TRUE(g["entity"].is_null());
    EXPECT_EQ(g["resolution"], 256);
    // A 10 m/s wind over 100 km of fetch: about 2.2 m significant height.
    EXPECT_NEAR(g["significant_height_m"].get<double>(), 2.2, 0.2);
    EXPECT_GT(g["peak_period_s"].get<double>(), 4.0);
}

TEST_F(OceanCommands, SetCreatesTheOceanAndMovesTheSeaLevel) {
    const Json g = ok("ocean.set", {{"wind_from_weather", false},
                                    {"wind_speed", 6.0},
                                    {"sea_level", -2.5},
                                    {"resolution", 64},
                                    {"cascade_m", {200.0, 40.0, 8.0}}});
    EXPECT_EQ(g["in_scene"], true);
    EXPECT_FLOAT_EQ(g["sea_level"].get<float>(), -2.5F);
    EXPECT_FLOAT_EQ(g["effective_wind_speed"].get<float>(), 6.0F);
    const entt::entity e = s::find_ocean(scene.registry());
    ASSERT_NE(e, entt::entity{entt::null});
    EXPECT_EQ(scene.registry().get<s::Ocean>(e).resolution, 64U);
    // A second set edits the same ocean.
    (void)ok("ocean.set", {{"swell", 0.7}});
    EXPECT_FLOAT_EQ(scene.registry().get<s::Ocean>(e).swell, 0.7F);
}

TEST_F(OceanCommands, SetIsAllOrNothing) {
    (void)ok("ocean.set", {{"swell", 0.2}});
    const std::string msg = err("ocean.set", {{"swell", 0.9}, {"resolution", 100}}, code::invalid_params);
    EXPECT_TRUE(contains(msg, "resolution")) << msg;
    const entt::entity e = s::find_ocean(scene.registry());
    EXPECT_FLOAT_EQ(scene.registry().get<s::Ocean>(e).swell, 0.2F);
    EXPECT_TRUE(contains(err("ocean.set", {{"sea_level", "high"}}, code::invalid_params), "sea_level"));
    EXPECT_TRUE(contains(err("ocean.set", {{"tide", 1}}, code::invalid_params), "tide"));
}

TEST_F(OceanCommands, HeightSamplesTheReference) {
    EXPECT_TRUE(contains(err("ocean.height", {{"x", 0}, {"z", 0}}, code::invalid_params), "no ocean"));
    (void)ok("ocean.set", {{"amplitude", 0.0}, {"sea_level", 3.0}, {"resolution", 64},
                           {"cascade_m", {200.0, 40.0, 8.0}}});
    EXPECT_FLOAT_EQ(ok("ocean.height", {{"x", 10.0}, {"z", -4.0}})["height"].get<float>(), 3.0F);
    (void)ok("ocean.set", {{"amplitude", 1.0}});
    const Json many = ok("ocean.height", {{"points", {{0.0, 0.0}, {25.0, 7.0}, {-90.0, 40.0}}}});
    ASSERT_EQ(many["heights"].size(), 3U);
    const Json one = ok("ocean.height", {{"x", 25.0}, {"z", 7.0}});
    EXPECT_FLOAT_EQ(many["heights"][1].get<float>(), one["height"].get<float>());
    EXPECT_TRUE(contains(err("ocean.height", {{"x", 1.0}}, code::invalid_params), "both"));
    EXPECT_TRUE(contains(err("ocean.height", {{"x", 1.0}, {"z", 1.0}, {"points", Json::array()}},
                             code::invalid_params),
                         "either"));
    EXPECT_TRUE(contains(err("ocean.height", Json{{"points", Json::array({Json::array({1.0})})}}, code::invalid_params), "[x, z]"));
}

// #356: batch points carry the same +-1e6 m bound as x and z; a finite
// double beyond FLT_MAX used to become inf on the way to the sampler.
TEST_F(OceanCommands, HeightBoundsEveryBatchPoint) {
    (void)ok("ocean.set", {{"resolution", 64}, {"cascade_m", {200.0, 40.0, 8.0}}});
    EXPECT_EQ(err("ocean.height", Json{{"points", {{1e30, 0.0}}}}, code::invalid_params),
              "points[0]: x: expected a number in [-1000000, 1000000]");
    EXPECT_EQ(err("ocean.height", Json{{"points", {{0.0, 0.0}, {1.0, 2.0}, {3.0, 4.0}, {5.0, -2.0e6}}}},
                  code::invalid_params),
              "points[3]: z: expected a number in [-1000000, 1000000]");
    EXPECT_TRUE(contains(err("ocean.height", {{"x", 2.0e6}, {"z", 0.0}}, code::invalid_params), "x"));
    // The bound itself is in range, and the heights there are finite.
    const Json edge = ok("ocean.height", {{"points", {{1.0e6, -1.0e6}, {-1.0e6, 1.0e6}}}});
    ASSERT_EQ(edge["heights"].size(), 2U);
    for (const Json& h : edge["heights"]) EXPECT_TRUE(std::isfinite(h.get<float>())) << edge.dump();
}

} // namespace
