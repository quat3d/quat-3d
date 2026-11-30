// R13.2: the Lua `weather` table — get, set (with an eased transition: the
// roadmap's Lua set_weather) and strike — the same surface as the remote
// weather.* commands.

#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/weather_api.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/weather_transition.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

namespace w = engine::weather;

TEST_F(ScriptTest, WeatherFromLua) {
    write("weather.lua", R"(
        function on_start(self)
            print("before", weather.get().present)
            local s = weather.set({ precipitation = 0.2, precipitation_type = "snow",
                                    temperature_c = -3, accumulate = false })
            print("set", s.present, s.weather.precipitation_type,
                  string.format("%.1f", s.weather.precipitation))
            s = weather.set({ precipitation = 0.8, lightning = 0.5 }, 30)
            print("easing", string.format("%.1f", s.weather.precipitation),
                  string.format("%.1f", s.transition.target.precipitation),
                  string.format("%.0f", s.transition.duration_s))
            weather.strike({ seed = 3, bearing = { 1, 0 }, distance_m = 800 })
            weather.strike()
            local ok, err = pcall(weather.set, { precipitation = 3 })
            print("bad", ok, err)
            ok, err = pcall(weather.set, { precipitation = 0.5 }, -2)
            print("negative", ok, err)
            ok, err = pcall(weather.strike, { bearing = { 0, 0 } })
            print("bearing", ok, err)
            ok, err = pcall(weather.strike, { colour = "blue" })
            print("unknown", ok, err)
            ok, err = pcall(weather.strike, { seed = 1.5 })
            print("fraction", ok, err)
        end
    )");
    (void)scripted("forecaster", "weather.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "before\tfalse")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "set\ttrue\tsnow\t0.2"));
    EXPECT_TRUE(has_line(log, "easing\t0.2\t0.8\t30"));
    EXPECT_TRUE(has_line(log, "bad\tfalse\tset: "));
    EXPECT_TRUE(has_line(log, "negative\tfalse\tset: transition_s"));
    EXPECT_TRUE(has_line(log, "bearing\tfalse\tstrike: bearing must be a non-zero direction"));
    EXPECT_TRUE(has_line(log, "unknown\tfalse\tstrike: unknown option 'colour'"));
    EXPECT_TRUE(has_line(log, "fraction\tfalse\tstrike: seed must be a whole number"));
    const entt::entity e = w::find_weather(scene.registry());
    ASSERT_NE(e, entt::entity{entt::null});
    const auto* tr = scene.registry().try_get<w::WeatherTransition>(e);
    ASSERT_NE(tr, nullptr);
    EXPECT_FLOAT_EQ(tr->to.lightning, 0.5F);
    EXPECT_EQ(engine::scene::pending_lightning_requests(scene.registry()).size(), 2U);
}

} // namespace
} // namespace quat::test
