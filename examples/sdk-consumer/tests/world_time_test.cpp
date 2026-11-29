// A native module reading the world clock, the Sun and the season (P8.1,
// issue #173) through the installed read-only views only: the clock and
// season are created by name through the component codec, as a scene file
// would, and the module never sees their engine headers.

#include <expected>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/game/module.hpp"
#include "engine/game/module_set.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/season_view.hpp"
#include "engine/scene/world_clock_view.hpp"

namespace {

// What the module saw on its last run (a singleton component).
struct Dusk {
    bool                 lamps_lit = false;
    double               local_hours = -1.0;
    float                sun_elevation_deg = 0.0F;
    double               day_length_h = 0.0;
    engine::scene::Season season = engine::scene::Season::spring;
    float                temperature_c = -100.0F;
};

void watch_the_sky(engine::game::SystemContext& context, float /*dt*/) {
    entt::registry& r = context.registry();
    Dusk&           dusk = r.ctx().emplace<Dusk>();
    if (const auto clock = engine::scene::read_world_clock(r)) dusk.local_hours = clock->local_hours;
    if (const auto sun = engine::scene::read_sun(r)) {
        dusk.sun_elevation_deg = sun->elevation_deg;
        dusk.lamps_lit = sun->elevation_deg < -4.0F;
    }
    if (const auto day = engine::scene::read_daylight(r)) dusk.day_length_h = day->day_length_h;
    if (const auto season = engine::scene::read_season(r)) {
        dusk.season = season->season;
        dusk.temperature_c = season->temperature_c;
    }
}

std::expected<void, engine::core::Error> sky_module(engine::game::Registrar& registrar) {
    registrar.system({.name = "consumer_sky.watch",
                      .phase = engine::game::Phase::pre_render,
                      .run = &watch_the_sky});
    return {};
}

TEST(SdkConsumer, ModuleReadsTheClockSunAndSeason) {
    const engine::game::ModuleEntry modules[] = {{"consumer_sky", &sky_module}};
    auto set = engine::game::ModuleSet::load(modules, engine::scene::component_registry(), {});
    ASSERT_TRUE(set) << set.error().message;

    engine::scene::Scene scene;
    engine::game::Services services;
    engine::game::SystemContext context(scene, services);
    // No clock: the views are empty and the lamps stay off.
    set->run(engine::game::Phase::pre_render, context, 0.0F);
    EXPECT_FALSE(scene.registry().ctx().get<Dusk>().lamps_lit);
    EXPECT_EQ(scene.registry().ctx().get<Dusk>().local_hours, -1.0);

    const entt::entity world = scene.create_entity("world");
    ASSERT_TRUE(engine::scene::apply_component(
        scene.registry(), world, "world_clock",
        {{"datetime", "2026-12-21T19:00:00+01:00"}, {"utc_offset_h", 1.0}, {"latitude_deg", 48.8566},
         {"longitude_deg", 2.3522}, {"time_scale", 0.0}},
        true));
    ASSERT_TRUE(engine::scene::apply_component(scene.registry(), world, "season", {{"weather_auto", false}}, true));
    scene.tick(0.0F);
    set->run(engine::game::Phase::pre_render, context, 0.0F);

    const Dusk& dusk = scene.registry().ctx().get<Dusk>();
    EXPECT_DOUBLE_EQ(dusk.local_hours, 19.0);
    EXPECT_LT(dusk.sun_elevation_deg, -4.0F) << "a winter evening in Paris";
    EXPECT_TRUE(dusk.lamps_lit);
    EXPECT_NEAR(dusk.day_length_h, 8.2, 0.2); // Paris at the winter solstice
    EXPECT_EQ(dusk.season, engine::scene::Season::winter);
    EXPECT_LT(dusk.temperature_c, 15.0F);
}

} // namespace
