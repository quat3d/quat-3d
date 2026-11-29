// The season system reports its discrete transitions to the scene change log
// (A11.2, #206): a new season, year or local day to the season entity, and a
// new weather period to the weather entity. Its continuous ticks stay quiet.

#include <cstdint>
#include <vector>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "engine/astro/time.hpp"
#include "engine/core/event_ring.hpp"
#include "engine/scene/scene_changes.hpp"
#include "engine/scene/season.hpp"
#include "engine/scene/world_clock.hpp"
#include "engine/weather/weather_state.hpp"
#include "scene/season_world.hpp"

namespace {

namespace a = engine::astro;
namespace s = engine::scene;
namespace w = engine::weather;
using engine::core::EventKind;
using engine::core::EventRing;
using engine::test::SeasonWorld;

// The components each entity reported this frame (component_changed only).
struct Reported {
    std::uint64_t season = 0;
    std::uint64_t weather = 0;
    std::size_t   others = 0; // events naming any other entity
};

class SeasonChanges : public ::testing::Test {
protected:
    EventRing ring{1024};

    Reported frame(SeasonWorld& world) {
        const std::uint64_t before = ring.last_seq();
        auto*               log = s::change_log(world.r);
        EXPECT_NE(log, nullptr);
        if (log != nullptr) (void)log->flush(ring, 0.0);
        Reported           out;
        const auto         id = [](entt::entity e) { return static_cast<std::uint32_t>(entt::to_integral(e)); };
        const entt::entity we = w::find_weather(world.r);
        for (const auto& e : ring.query(before, 1000).events) {
            if (e.kind != EventKind::component_changed) {
                ++out.others;
            } else if (e.entity_a == id(world.season)) {
                out.season |= e.components;
                if (we == world.season) out.weather |= e.components;
            } else if (we != entt::null && e.entity_a == id(we)) {
                out.weather |= e.components;
            } else {
                ++out.others;
            }
        }
        return out;
    }
};

const std::uint64_t k_season_bit = s::SceneChangeLog::component_bit("season");
const std::uint64_t k_weather_bit = s::SceneChangeLog::component_bit("weather");

TEST_F(SeasonChanges, ReportedExactlyOnSeasonAndWeatherPeriodTransitions) {
    ASSERT_NE(k_season_bit, 0U);
    ASSERT_NE(k_weather_bit, 0U);
    // A four-hour year at one-second steps, no clock: four seasons and
    // ~122 weather periods over 14400 frames.
    s::SeasonState st;
    st.mode = s::SeasonMode::independent;
    st.phase_rate = 1.0 / (4.0 * 3600.0);
    st.weather_seed = 3;
    SeasonWorld world(st, nullptr);
    s::attach_change_log(world.r);
    (void)frame(world);

    int seasons = 0;
    int periods = 0;
    int reported = 0;
    for (int i = 0; i < 4 * 3600; ++i) {
        const s::Season     season = s::dominant_season(world.sample().weights);
        const std::int64_t  period = world.sample().weather_period;
        const w::WeatherDay day = world.sample().weather_day;
        const std::int32_t  year = world.state().year;
        world.tick(1.0F);
        const bool new_season = s::dominant_season(world.sample().weights) != season;
        const bool new_year = world.state().year != year;
        const bool new_weather = world.sample().weather_period != period || !(world.sample().weather_day == day);
        seasons += new_season;
        periods += new_weather;
        const Reported r = frame(world);
        reported += r.season != 0;
        EXPECT_EQ(r.others, 0U) << "frame " << i;
        EXPECT_EQ((r.season & k_season_bit) != 0, new_season || new_year || new_weather) << "frame " << i;
        EXPECT_EQ((r.weather & k_weather_bit) != 0, new_weather) << "frame " << i;
    }
    EXPECT_GE(seasons, 4);
    EXPECT_GT(periods, 100);
    EXPECT_LT(reported, 200) << "a few events per in-game day, not one per frame";
}

TEST_F(SeasonChanges, ADayRolloverIsReportedAndTheHoursBetweenAreQuiet) {
    // An hour per second at Paris, manual season, weather held: only the
    // two local midnights of two days report.
    s::WorldClock paris;
    paris.utc = a::utc_from_civil({2026, 6, 21, 12, 0, 0.0}, 0);
    paris.latitude_deg = 48.8566;
    paris.longitude_deg = 2.3522;
    paris.utc_offset_min = 120;
    paris.time_scale = 3600.0;
    s::SeasonState st;
    st.mode = s::SeasonMode::manual;
    st.weather_auto = false;
    SeasonWorld world(st, &paris);
    s::attach_change_log(world.r);
    (void)frame(world);

    int days = 0;
    for (int i = 0; i < 48; ++i) {
        world.tick(1.0F);
        const Reported r = frame(world);
        days += (r.season & k_season_bit) != 0;
        EXPECT_EQ(r.weather, 0U) << "the weather is held";
    }
    EXPECT_EQ(days, 2);
}

TEST_F(SeasonChanges, AHeldSeasonWithoutAClockIsQuiet) {
    s::SeasonState st;
    st.mode = s::SeasonMode::manual;
    SeasonWorld world(st, nullptr);
    s::attach_change_log(world.r);
    (void)frame(world);
    for (int i = 0; i < 600; ++i) {
        world.tick(1.0F / 60.0F);
        const Reported r = frame(world);
        EXPECT_EQ(r.season, 0U) << "frame " << i;
        EXPECT_EQ(r.weather, 0U) << "frame " << i;
    }
}

// A year written straight into the state (a script or the editor bypassing
// the codec) mid-season is still a transition: the frame compares it with
// the previous frame's year, not with itself.
TEST_F(SeasonChanges, AYearChangeAloneIsReported) {
    s::SeasonState st;
    st.mode = s::SeasonMode::manual;
    st.year_phase = s::season_centre(s::Season::summer);
    st.weather_auto = false; // a new year also reseeds the weather: isolate the year
    SeasonWorld world(st, nullptr);
    s::attach_change_log(world.r);
    world.tick(1.0F / 60.0F);
    (void)frame(world);
    world.state().year += 1;
    world.tick(1.0F / 60.0F);
    EXPECT_NE(frame(world).season & k_season_bit, 0U) << "the new year";
    world.tick(1.0F / 60.0F);
    EXPECT_EQ(frame(world).season, 0U) << "the year after is held";
}

} // namespace
