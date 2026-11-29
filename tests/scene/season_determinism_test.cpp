// SeasonState determinism (R25.1): the same simulated span gives the same
// season and weather whatever the frame rate or the clock's acceleration, and
// switching modes mid-run moves neither the phase nor the date.

#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "engine/astro/time.hpp"
#include "engine/scene/season.hpp"
#include "engine/scene/world_clock.hpp"
#include "engine/weather/climate.hpp"
#include "engine/weather/weather_state.hpp"
#include "scene/season_world.hpp"

namespace {

namespace a = engine::astro;
namespace s = engine::scene;
namespace w = engine::weather;
using engine::test::SeasonWorld;

// Ticks `world` through exactly `span` simulated seconds with frames from
// `next_dt` (the last frame trimmed to land on the span).
void run(SeasonWorld& world, double span, const std::function<float(int)>& next_dt) {
    double done = 0.0;
    for (int i = 0; done < span; ++i) {
        float dt = next_dt(i);
        if (done + static_cast<double>(dt) > span) dt = static_cast<float>(span - done);
        if (!(dt > 0.0F)) break;
        world.tick(dt);
        done += static_cast<double>(dt);
    }
}

[[nodiscard]] float irregular(int i) {
    // 5 ms .. 50 ms, deterministic.
    const std::uint32_t h = static_cast<std::uint32_t>(i) * 2654435761U;
    return 0.005F + 0.045F * static_cast<float>(h >> 8U) / static_cast<float>(1U << 24U);
}

struct Rates {
    const char*                name;
    std::function<float(int)> dt;
};
const std::vector<Rates> k_rates = {
    {"30 Hz", [](int) { return 1.0F / 30.0F; }},
    {"144 Hz", [](int) { return 1.0F / 144.0F; }},
    {"irregular", irregular},
};

// Everything that must agree between two runs over the same span.
void expect_same_course(SeasonWorld& x, SeasonWorld& y, const char* label, float surface_tol) {
    EXPECT_EQ(x.state().year, y.state().year) << label;
    EXPECT_NEAR(x.state().year_phase, y.state().year_phase, 1e-9) << label;
    EXPECT_LT(std::llabs(x.world_clock().utc.ns - y.world_clock().utc.ns), 1'000'000) << label;
    EXPECT_EQ(x.sample().weather_period, y.sample().weather_period) << label;
    EXPECT_EQ(x.sample().weather_day, y.sample().weather_day) << label;
    const w::WeatherState& p = x.weather();
    const w::WeatherState& q = y.weather();
    EXPECT_NEAR(p.cloud_cover, q.cloud_cover, 1e-3F) << label;
    EXPECT_NEAR(p.precipitation, q.precipitation, 1e-3F) << label;
    EXPECT_EQ(p.precipitation_type, q.precipitation_type) << label;
    EXPECT_NEAR(p.wind_speed, q.wind_speed, 1e-2F) << label;
    EXPECT_NEAR(p.temperature_c, q.temperature_c, 1e-2F) << label;
    // The surfaces integrate the forcing: exact for piecewise-constant
    // forcing, so frame sizes leave a small difference.
    EXPECT_NEAR(p.wetness, q.wetness, surface_tol) << label;
    EXPECT_NEAR(p.snow, q.snow, surface_tol) << label;
}

TEST(SeasonFrameRate, IndependentYearIsTheSameAtAnyFrameRate) {
    s::WorldClock c;
    c.utc = a::utc_from_civil({2026, 1, 10, 12, 0, 0.0}, 60);
    c.utc_offset_min = 60;
    c.time_scale = 120.0; // a 12-minute day
    c.fixed_day = true;
    s::SeasonState st;
    st.mode = s::SeasonMode::independent;
    st.year_phase = 0.80; // early winter
    st.drive_clock_date = true;
    st.weather_seed = 7;
    const std::int64_t first_period = SeasonWorld(st, &c).sample().weather_period;
    std::vector<std::unique_ptr<SeasonWorld>> worlds;
    for (const Rates& rate : k_rates) {
        worlds.push_back(std::make_unique<SeasonWorld>(st, &c));
        run(*worlds.back(), 120.0, rate.dt); // two simulated minutes: 1/20 of the year
    }
    EXPECT_GT(worlds[0]->sample().weather_period, first_period + 2) << "the span crosses periods";
    for (std::size_t i = 1; i < worlds.size(); ++i) {
        expect_same_course(*worlds[0], *worlds[i], k_rates[i].name, 0.02F);
    }
}

TEST(SeasonFrameRate, ClockYearIsTheSameAtAnyFrameRate) {
    s::WorldClock c;
    c.utc = a::utc_from_civil({2027, 1, 5, 9, 0, 0.0}, 60);
    c.utc_offset_min = 60;
    c.time_scale = 20000.0; // a day in 4.3 s: several weather periods per minute
    s::SeasonState st;
    st.weather_seed = 3;
    std::vector<std::unique_ptr<SeasonWorld>> worlds;
    for (const Rates& rate : k_rates) {
        worlds.push_back(std::make_unique<SeasonWorld>(st, &c));
        run(*worlds.back(), 60.0, rate.dt);
    }
    for (std::size_t i = 1; i < worlds.size(); ++i) {
        expect_same_course(*worlds[0], *worlds[i], k_rates[i].name, 0.03F);
    }
}

// The surfaces over the same two world days at 100x and at 1e6x real time,
// compared at each 1e6x frame (9.3 world hours, 56 sub-steps): sub-stepping
// keeps the snowfalls, thaws and drying of the slow run. Seeds 27 and 36 snow,
// thaw, soak and dry within the span.
TEST(SeasonFrameRate, AcceleratedClockSubStepsTheWeather) {
    constexpr float k_dt = 1.0F / 30.0F;
    for (const std::uint32_t seed : {27U, 36U}) {
        s::WorldClock c;
        c.utc = a::utc_from_civil({2027, 1, 20, 0, 0, 0.0}, 60);
        c.utc_offset_min = 60;
        s::SeasonState st;
        st.weather_seed = seed;
        SeasonWorld slow(st, &c);
        slow.world_clock().time_scale = 100.0;
        SeasonWorld fast(st, &c);
        fast.world_clock().time_scale = 1.0e6;
        bool saw_snow = false;
        bool saw_wet = false;
        for (int k = 0; k < 6; ++k) {
            fast.tick(k_dt);
            for (int j = 0; j < 10000; ++j) slow.tick(k_dt);
            saw_snow = saw_snow || slow.weather().snow > 0.5F;
            saw_wet = saw_wet || slow.weather().wetness > 0.5F;
            const std::string label = "seed " + std::to_string(seed) + " frame " + std::to_string(k);
            EXPECT_NEAR(fast.weather().snow, slow.weather().snow, 0.05F) << label;
            EXPECT_NEAR(fast.weather().wetness, slow.weather().wetness, 0.05F) << label;
            EXPECT_EQ(fast.sample().weather_period, slow.sample().weather_period) << label;
        }
        EXPECT_TRUE(saw_snow && saw_wet) << "seed " << seed << " exercises snow and wet ground";
    }
}

// clock -> independent -> manual -> clock with drive_clock_date: no phase or
// date jump at a switch, except the documented snap back to the clock's own
// phase on returning to clock mode (at most the day the date was pinned to).
TEST(SeasonModes, SwitchingModesMidRunIsContinuous) {
    constexpr float k_dt = 1.0F / 60.0F;
    s::WorldClock   c;
    c.utc = a::utc_from_civil({2026, 4, 2, 12, 0, 0.0}, 120);
    c.utc_offset_min = 120;
    c.latitude_deg = 48.8566;
    c.longitude_deg = 2.3522;
    c.time_scale = 120.0;
    s::SeasonState st;
    st.drive_clock_date = true;
    st.phase_rate = 1.0 / 2400.0;
    SeasonWorld world(st, &c);
    for (int i = 0; i < 60; ++i) world.tick(k_dt);

    const double day_phase = 1.0 / w::k_tropical_year_days;
    const auto   switch_to = [&](s::SeasonMode mode, double max_phase_step, const char* what) {
        const double       phase = world.state().year_phase;
        const double       days = world.sample().season_days;
        const std::int64_t utc = world.world_clock().utc.ns;
        world.state().mode = mode;
        world.tick(k_dt);
        double step = world.state().year_phase - phase;
        step -= std::round(step);
        EXPECT_LE(std::abs(step), max_phase_step) << what;
        EXPECT_NEAR(world.sample().season_days - days, step * w::k_tropical_year_days, 1e-6) << what;
        // The clock moves on by its own frame (2 s), or (pinned to the
        // phase's day) by at most a day.
        const double moved_s = static_cast<double>(world.world_clock().utc.ns - utc) * 1e-9;
        return moved_s;
    };
    const double frame_rate = static_cast<double>(k_dt) * st.phase_rate;
    // clock -> independent: the phase continues at phase_rate from where it was.
    EXPECT_NEAR(switch_to(s::SeasonMode::independent, frame_rate * 1.001, "to independent"), 2.0, 1e-3);
    for (int i = 0; i < 600; ++i) world.tick(k_dt);
    // independent -> manual: the phase holds, the clock runs on.
    EXPECT_NEAR(switch_to(s::SeasonMode::manual, 0.0, "to manual"), 2.0, 1e-3);
    for (int i = 0; i < 600; ++i) world.tick(k_dt);
    // manual -> clock: the clock's date was the phase's day, so the snap to
    // the clock's own phase is under a day; the clock is not moved.
    EXPECT_NEAR(switch_to(s::SeasonMode::clock, day_phase, "back to clock"), 2.0, 1e-3);
}

// Clock mode caches the season year's interval instead of solving the Sun
// every frame: the year still turns at the equinox, in both hemispheres.
TEST(SeasonClockYear, CachedYearTurnsAtTheEquinox) {
    for (const double lat : {48.8566, -33.8688}) {
        const bool    south = lat < 0.0;
        s::WorldClock c;
        c.utc = south ? a::utc_from_civil({2027, 9, 22, 0, 0, 0.0}, 0) : a::utc_from_civil({2027, 3, 20, 0, 0, 0.0}, 0);
        c.latitude_deg = lat;
        c.time_scale = 3600.0; // an hour per simulated second
        SeasonWorld world({}, &c);
        int turned = 0;
        std::int32_t last = world.state().year;
        for (int i = 0; i < 48 * 4; ++i) { // two days in 15-minute frames
            world.tick(0.25F);
            const a::UtcTime now = world.world_clock().utc;
            EXPECT_EQ(world.state().year, s::season_year_at(now, south)) << lat << " frame " << i;
            turned += world.state().year != last;
            last = world.state().year;
        }
        EXPECT_EQ(turned, 1) << lat;
        EXPECT_EQ(last, 2027) << lat;
    }
}

} // namespace
