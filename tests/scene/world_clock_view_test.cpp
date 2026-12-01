// The SDK's read-only world clock and season views (P8.1, issue #173) against
// the engine's own implementation: every value identical to the component,
// the derived sky, the almanac, the season sample and the time.get /
// season.get reports.

#include <cmath>
#include <string>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/astro/sky_state.hpp"
#include "engine/astro/time.hpp"
#include "engine/scene/season.hpp"
#include "engine/scene/season_api.hpp"
#include "engine/scene/season_view.hpp"
#include "engine/scene/world_clock.hpp"
#include "engine/scene/world_clock_api.hpp"
#include "engine/scene/world_clock_view.hpp"
#include "scene/season_world.hpp"

namespace {

namespace a = engine::astro;
namespace s = engine::scene;

[[nodiscard]] s::WorldClock paris_at(int month, int day, int hour, int minute) {
    s::WorldClock c;
    c.utc = a::utc_from_civil({2026, month, day, hour, minute, 0.0}, c.utc_offset_min);
    return c;
}

[[nodiscard]] entt::entity add_clock(entt::registry& r, const s::WorldClock& c) {
    const entt::entity e = r.create();
    r.emplace<s::WorldClock>(e, c);
    s::apply_world_clock(r);
    return e;
}

TEST(WorldClockView, NothingWithoutAClock) {
    const entt::registry r;
    EXPECT_FALSE(s::read_world_clock(r));
    EXPECT_FALSE(s::read_sun(r));
    EXPECT_FALSE(s::read_daylight(r));
    EXPECT_FALSE(s::read_season(r));
}

TEST(WorldClockView, ClockFieldsAndLocalTime) {
    entt::registry      r;
    s::WorldClock       c = paris_at(6, 21, 21, 30);
    c.time_scale = 72.0;
    const entt::entity  e = add_clock(r, c);
    const auto          v = s::read_world_clock(r);
    ASSERT_TRUE(v);
    EXPECT_EQ(v->entity, e);
    EXPECT_TRUE(v->enabled);
    EXPECT_EQ(v->utc, c.utc);
    EXPECT_EQ(v->local.year, 2026);
    EXPECT_EQ(v->local.month, 6);
    EXPECT_EQ(v->local.day, 21);
    EXPECT_EQ(v->local.hour, 21);
    EXPECT_EQ(v->local.minute, 30);
    EXPECT_DOUBLE_EQ(v->local_hours, 21.5);
    EXPECT_EQ(v->utc_offset_min, c.utc_offset_min);
    EXPECT_EQ(v->latitude_deg, c.latitude_deg);
    EXPECT_EQ(v->longitude_deg, c.longitude_deg);
    EXPECT_EQ(v->north_offset_deg, c.north_offset_deg);
    EXPECT_EQ(v->time_scale, 72.0);
    EXPECT_DOUBLE_EQ(v->day_seconds, 1200.0); // a 20-minute day
    EXPECT_EQ(v->fixed_day, c.fixed_day);
    EXPECT_EQ(v->drives_sun, c.drive_sun);

    r.get<s::WorldClock>(e).time_scale = 0.0;
    EXPECT_TRUE(std::isinf(s::read_world_clock(r)->day_seconds)) << "a frozen clock's day never ends";
}

TEST(WorldClockView, LocalHoursWrapAcrossTheDateLine) {
    // 23:00 UTC is 09:00 next day at +10:00 and 13:00 the same day at -10:00.
    const a::UtcTime t = a::utc_from_civil({2026, 1, 1, 23, 0, 0.0}, 0);
    EXPECT_DOUBLE_EQ(s::local_hours_of(t, 600), 9.0);
    EXPECT_DOUBLE_EQ(s::local_hours_of(t, -600), 13.0);
    EXPECT_DOUBLE_EQ(s::local_hours_of(t, 0), 23.0);
}

TEST(WorldClockView, DisabledClockHasNoSun) {
    entt::registry r;
    s::WorldClock  c = paris_at(6, 21, 12, 0);
    c.enabled = false;
    (void)add_clock(r, c);
    const auto v = s::read_world_clock(r);
    ASSERT_TRUE(v);
    EXPECT_FALSE(v->enabled);
    EXPECT_FALSE(s::read_sun(r));
    EXPECT_FALSE(s::read_daylight(r));
}

void expect_same_sun(const s::SunView& v, const a::SkyState& sky) {
    EXPECT_EQ(v.direction, sky.sun_direction);
    EXPECT_EQ(v.elevation_deg, sky.sun_elevation_deg);
    EXPECT_EQ(v.azimuth_deg, sky.sun_azimuth_deg);
    EXPECT_EQ(v.disc_visible, sky.sun_disc_visible);
    EXPECT_EQ(v.illuminance_lux, sky.sun_illuminance_lux);
}

TEST(WorldClockView, SunIsTheClocksDerivedSky) {
    entt::registry     r;
    const entt::entity e = add_clock(r, paris_at(6, 21, 21, 45));
    s::world_clock_system(r, 1.0F);
    const auto sun = s::read_sun(r);
    ASSERT_TRUE(sun);
    expect_same_sun(*sun, r.get<a::SkyState>(e));
    // Around Paris' midsummer sunset: low in the north-west.
    EXPECT_LT(sun->elevation_deg, 5.0F);
    EXPECT_GT(sun->elevation_deg, -8.0F);
    EXPECT_GT(sun->azimuth_deg, 270.0F);
    EXPECT_NEAR(glm::length(sun->direction), 1.0F, 1e-5F);

    // As time.get reports it.
    const nlohmann::json report = s::world_clock_report(r);
    EXPECT_EQ(report["sun"]["elevation_deg"].get<float>(), sun->elevation_deg);
    EXPECT_EQ(report["sun"]["azimuth_deg"].get<float>(), sun->azimuth_deg);
}

TEST(WorldClockView, SunFollowsAnEditNotYetApplied) {
    entt::registry     r;
    const entt::entity e = add_clock(r, paris_at(6, 21, 12, 0));
    s::WorldClock&     c = r.get<s::WorldClock>(e);
    c.utc = a::utc_from_civil({2026, 12, 21, 0, 0, 0.0}, c.utc_offset_min); // midnight, no apply
    const auto sun = s::read_sun(r);
    ASSERT_TRUE(sun);
    expect_same_sun(*sun, a::compute_sky_state(c.utc, s::observer_of(c)));
    EXPECT_LT(sun->elevation_deg, -4.0F) << "lamps on";
}

TEST(WorldClockView, SunFollowsAnObserverEditNotYetApplied) {
    entt::registry     r;
    const entt::entity e = add_clock(r, paris_at(6, 21, 9, 0));
    const a::SkyState  derived = r.get<a::SkyState>(e);
    s::WorldClock&     c = r.get<s::WorldClock>(e);

    c.latitude_deg = -33.87; // Sydney's latitude, no apply
    auto sun = s::read_sun(r);
    ASSERT_TRUE(sun);
    expect_same_sun(*sun, a::compute_sky_state(c.utc, s::observer_of(c)));
    EXPECT_GT(std::abs(sun->elevation_deg - derived.sun_elevation_deg), 10.0F)
        << "the Sun must move with the observer, not keep the stale sky";

    c.latitude_deg = 48.8566;
    c.north_offset_deg = 90.0; // rotate the world's compass, no apply
    sun = s::read_sun(r);
    ASSERT_TRUE(sun);
    expect_same_sun(*sun, a::compute_sky_state(c.utc, s::observer_of(c)));
    EXPECT_EQ(sun->elevation_deg, derived.sun_elevation_deg);
    EXPECT_GT(glm::length(sun->direction - derived.sun_direction), 0.1F)
        << "the world direction must follow north_offset_deg";
}

TEST(WorldClockView, DefaultViewsNameNoEntity) {
    EXPECT_EQ(s::WorldClockView{}.entity, entt::entity{entt::null});
    EXPECT_EQ(s::SeasonView{}.entity, entt::entity{entt::null});
}

TEST(WorldClockView, DaylightIsTheClocksAlmanac) {
    entt::registry     r;
    const entt::entity e = add_clock(r, paris_at(6, 21, 12, 0));
    const auto         d = s::read_daylight(r);
    ASSERT_TRUE(d);
    const s::DayAlmanac day = s::day_almanac(r.get<s::WorldClock>(e));
    EXPECT_EQ(d->day_start, day.day_start);
    EXPECT_EQ(d->sunrise, day.sunrise);
    EXPECT_EQ(d->sunset, day.sunset);
    EXPECT_EQ(d->solar_noon, day.solar_noon);
    EXPECT_EQ(d->civil_dawn, day.civil_dawn);
    EXPECT_EQ(d->civil_dusk, day.civil_dusk);
    EXPECT_FALSE(d->polar_day);
    EXPECT_FALSE(d->polar_night);
    EXPECT_EQ(d->day_length_h, s::daylight_hours(day));
    EXPECT_NEAR(d->day_length_h, 16.1, 0.1); // Paris at midsummer
    ASSERT_TRUE(d->sunset);
    EXPECT_NEAR(s::local_hours_of(*d->sunset, 120), 21.95, 0.1); // ~21:57 CEST
}

TEST(WorldClockView, PolarDayAndNight) {
    entt::registry     r;
    s::WorldClock      c = paris_at(6, 21, 12, 0);
    c.latitude_deg = 78.2; // Svalbard
    const entt::entity e = add_clock(r, c);
    auto               d = s::read_daylight(r);
    ASSERT_TRUE(d);
    EXPECT_TRUE(d->polar_day);
    EXPECT_EQ(d->day_length_h, 24.0);
    r.get<s::WorldClock>(e).utc = a::utc_from_civil({2026, 12, 21, 12, 0, 0.0}, c.utc_offset_min);
    d = s::read_daylight(r);
    ASSERT_TRUE(d);
    EXPECT_TRUE(d->polar_night);
    EXPECT_EQ(d->day_length_h, 0.0);
}

TEST(SeasonView, IsTheDerivedSample) {
    const s::WorldClock clock = paris_at(7, 15, 15, 0);
    engine::test::SeasonWorld world(s::SeasonState{}, &clock);
    world.tick(1.0F);
    const auto v = s::read_season(world.r);
    ASSERT_TRUE(v);
    const s::SeasonSample& smp = world.sample();
    EXPECT_EQ(v->entity, world.season);
    EXPECT_EQ(v->mode, s::SeasonMode::clock);
    EXPECT_EQ(v->year_phase, smp.year_phase);
    EXPECT_EQ(v->year, smp.year);
    EXPECT_EQ(v->weights, smp.weights);
    EXPECT_EQ(v->season, s::Season::summer);
    EXPECT_EQ(v->season, s::dominant_season(smp.weights));
    EXPECT_EQ(v->southern, smp.southern);
    EXPECT_TRUE(v->has_clock);
    EXPECT_EQ(v->day_length_h, smp.day_length_h);
    EXPECT_EQ(v->polar_day, smp.polar_day);
    EXPECT_EQ(v->polar_night, smp.polar_night);
    EXPECT_EQ(v->mean_temperature_c, smp.climate.mean_temperature_c);
    EXPECT_EQ(v->precipitation_chance, smp.climate.precipitation_chance);
    EXPECT_EQ(v->cloud_cover, smp.climate.cloud_cover);

    // As season.get reports it.
    const nlohmann::json report = s::season_report(world.r);
    EXPECT_EQ(report["season"].get<std::string>(), s::k_season_names[static_cast<std::size_t>(v->season)]);
    EXPECT_EQ(report["day_length_h"].get<float>(), v->day_length_h);
    EXPECT_EQ(report["climate"]["temperature_c"].get<float>(), v->temperature_c);
    EXPECT_GT(v->temperature_c, 10.0F) << "a July afternoon in Paris";

    // The season's day length is the clock's daylight.
    const auto d = s::read_daylight(world.r);
    ASSERT_TRUE(d);
    EXPECT_EQ(v->day_length_h, static_cast<float>(d->day_length_h));
}

TEST(SeasonView, WithoutAClockAndDisabled) {
    s::SeasonState st;
    st.mode = s::SeasonMode::manual;
    st.year_phase = s::season_centre(s::Season::winter);
    st.weather_auto = false;
    engine::test::SeasonWorld world(st, nullptr);
    auto v = s::read_season(world.r);
    ASSERT_TRUE(v);
    EXPECT_EQ(v->mode, s::SeasonMode::manual);
    EXPECT_EQ(v->season, s::Season::winter);
    EXPECT_FALSE(v->has_clock);
    EXPECT_EQ(v->day_length_h, 12.0F);
    EXPECT_EQ(v->weights, s::season_weights(st.year_phase));

    world.state().enabled = false;
    s::apply_season(world.r);
    EXPECT_FALSE(s::read_season(world.r));
}

} // namespace
