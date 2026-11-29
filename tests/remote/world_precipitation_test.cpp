// R13.2 over remote control: eased weather transitions (weather.set
// transition_s), lightning strikes (weather.strike) and the precipitation
// render settings group.

#include <string>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/scene/precipitation_view.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/weather_transition.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace w = engine::weather;

class WorldPrecipitation : public quat::test::WorldCommands {
protected:
    void SetUp() override { register_commands(); }
};

TEST_F(WorldPrecipitation, TransitionEasesTheNamedFields) {
    ok("weather.set", {{"precipitation", 0.0}, {"wind_speed", 3.0}, {"accumulate", false}});
    const Json r = ok("weather.set", {{"precipitation", 0.9}, {"transition_s", 20}});
    // Nothing jumps: the state is where it was, the transition holds the target.
    EXPECT_FLOAT_EQ(r["weather"]["precipitation"].get<float>(), 0.0F);
    ASSERT_TRUE(r.contains("transition"));
    EXPECT_FLOAT_EQ(r["transition"]["duration_s"].get<float>(), 20.0F);
    EXPECT_FLOAT_EQ(r["transition"]["target"]["precipitation"].get<float>(), 0.9F);
    const entt::entity e = entity(r["entity"]);
    ASSERT_TRUE(reg().all_of<w::WeatherTransition>(e));
    // Halfway through the simulated time: halfway there (smoothstep at 0.5).
    w::weather_system(reg(), 10.0F);
    EXPECT_NEAR(reg().get<w::WeatherState>(e).precipitation, 0.45F, 1e-4F);
    EXPECT_FLOAT_EQ(reg().get<w::WeatherState>(e).wind_speed, 3.0F); // not named: unchanged
    w::weather_system(reg(), 10.0F);
    EXPECT_FLOAT_EQ(reg().get<w::WeatherState>(e).precipitation, 0.9F);
    EXPECT_FALSE(reg().all_of<w::WeatherTransition>(e));
}

TEST_F(WorldPrecipitation, SettingAtOnceCancelsATransition) {
    ok("weather.set", {{"precipitation", 0.9}, {"transition_s", 30}});
    const Json r = ok("weather.set", {{"precipitation", 0.2}});
    EXPECT_FALSE(r.contains("transition"));
    EXPECT_FLOAT_EQ(r["weather"]["precipitation"].get<float>(), 0.2F);
    EXPECT_EQ(reg().view<w::WeatherTransition>().size(), 0U);
}

TEST_F(WorldPrecipitation, TransitionRejectsBadDurations) {
    for (const Json& bad : {Json(-1), Json("long"), Json(1e9)}) {
        const std::string m = err("weather.set", {{"precipitation", 0.5}, {"transition_s", bad}},
                                  code::invalid_params);
        EXPECT_NE(m.find("transition_s"), std::string::npos) << m;
    }
    EXPECT_EQ(reg().view<w::WeatherState>().size(), 0U) << "nothing created on a bad request";
}

TEST_F(WorldPrecipitation, StrikeQueuesARequest) {
    const Json r = ok("weather.strike", {{"seed", 7}, {"bearing", {1, 0}}, {"distance_m", 900}});
    EXPECT_TRUE(r["queued"].get<bool>());
    auto view = reg().view<engine::scene::LightningRequest>();
    ASSERT_EQ(view.size(), 1U);
    const engine::scene::LightningRequest& req = view.get<engine::scene::LightningRequest>(*view.begin());
    EXPECT_EQ(req.seed, 7U);
    ASSERT_TRUE(req.bearing.has_value());
    EXPECT_FLOAT_EQ(req.bearing->x, 1.0F);
    EXPECT_FLOAT_EQ(req.distance_m, 900.0F);
    ok("weather.strike"); // all optional
    EXPECT_EQ(reg().view<engine::scene::LightningRequest>().size(), 2U);
}

TEST_F(WorldPrecipitation, StrikeRejectsBadParameters) {
    err("weather.strike", {{"bearing", {0, 0}}}, code::invalid_params);
    err("weather.strike", {{"bearing", "north"}}, code::invalid_params);
    err("weather.strike", {{"distance_m", 99999}}, code::invalid_params);
    err("weather.strike", {{"colour", "blue"}}, code::invalid_params);
    // A seed is a whole number: 1.5 is rejected, not truncated to 1.
    const std::string m = err("weather.strike", {{"seed", 1.5}}, code::invalid_params);
    EXPECT_NE(m.find("seed"), std::string::npos) << m;
    EXPECT_NE(m.find("integer"), std::string::npos) << m;
    err("weather.strike", {{"seed", -1}}, code::invalid_params);
    EXPECT_EQ(reg().view<engine::scene::LightningRequest>().size(), 0U);
}

// Without a seed each strike is a different bolt, and the response names the
// seed used so it can be repeated.
TEST_F(WorldPrecipitation, StrikesWithoutASeedDiffer) {
    const Json a = ok("weather.strike");
    const Json b = ok("weather.strike");
    EXPECT_NE(a["seed"], b["seed"]);
    const Json again = ok("weather.strike", {{"seed", a["seed"]}});
    EXPECT_EQ(again["seed"], a["seed"]);
}

// bearing takes [x, z] or [x, y, z] (y ignored).
TEST_F(WorldPrecipitation, StrikeBearingTakesTwoOrThreeComponents) {
    ok("weather.strike", {{"bearing", {0, 2}}});
    ok("weather.strike", {{"bearing", {3, 9, 0}}});
    auto view = reg().view<engine::scene::LightningRequest>();
    ASSERT_EQ(view.size(), 2U);
    for (const entt::entity e : view) {
        const auto& req = view.get<engine::scene::LightningRequest>(e);
        ASSERT_TRUE(req.bearing.has_value());
        EXPECT_NEAR(glm::length(*req.bearing), 1.0F, 1e-6F);
    }
    err("weather.strike", {{"bearing", {1, 2, 3, 4}}}, code::invalid_params);
    err("weather.strike", {{"bearing", {1, "x"}}}, code::invalid_params);
}

TEST_F(WorldPrecipitation, LightningIsAWeatherField) {
    const Json r = ok("weather.set", {{"lightning", 0.6}});
    EXPECT_FLOAT_EQ(r["weather"]["lightning"].get<float>(), 0.6F);
    err("weather.set", {{"lightning", 2}}, code::invalid_params);
}

} // namespace
