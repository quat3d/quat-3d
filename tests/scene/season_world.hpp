#pragma once

// A registry with a world clock (optional) and a season, ticked in
// Scene::tick's order for the systems involved (R25.1 season tests).

#include <bit>
#include <cstdint>

#include <entt/entity/registry.hpp>

#include "engine/scene/season.hpp"
#include "engine/scene/world_clock.hpp"
#include "engine/weather/weather_state.hpp"

namespace engine::test {

// One frame of the season's systems, in Scene::tick's order.
inline void tick_season(entt::registry& r, float dt) {
    scene::season_weather_system(r, dt);
    scene::world_clock_system(r, dt);
    scene::season_system(r, dt);
}

struct SeasonWorld {
    entt::registry r;
    entt::entity   clock = entt::null;
    entt::entity   season = entt::null;

    SeasonWorld(const scene::SeasonState& st, const scene::WorldClock* c) {
        if (c != nullptr) {
            clock = r.create();
            r.emplace<scene::WorldClock>(clock, *c);
            scene::apply_world_clock(r);
        }
        season = r.create();
        r.emplace<scene::SeasonState>(season, st);
        scene::apply_season(r);
    }
    void tick(float dt) { tick_season(r, dt); }
    scene::SeasonState&        state() { return r.get<scene::SeasonState>(season); }
    const scene::SeasonSample& sample() { return r.get<scene::SeasonSample>(season); }
    scene::WorldClock&         world_clock() { return r.get<scene::WorldClock>(clock); }
    weather::WeatherState&     weather() { return r.get<weather::WeatherState>(weather::find_weather(r)); }
};

// Every field bit for bit (not memcmp: the struct has padding, which differs
// between a constructed and a decoded state).
[[nodiscard]] inline bool same_weather(const weather::WeatherState& x, const weather::WeatherState& y) {
    const auto bits = [](float f) { return std::bit_cast<std::uint32_t>(f); };
    return bits(x.wind_dir_deg) == bits(y.wind_dir_deg) && bits(x.wind_speed) == bits(y.wind_speed) &&
           bits(x.gustiness) == bits(y.gustiness) && bits(x.turbulence) == bits(y.turbulence) &&
           bits(x.cloud_cover) == bits(y.cloud_cover) && bits(x.precipitation) == bits(y.precipitation) &&
           x.precipitation_type == y.precipitation_type && bits(x.wetness) == bits(y.wetness) &&
           bits(x.snow) == bits(y.snow) && bits(x.temperature_c) == bits(y.temperature_c) &&
           x.accumulate == y.accumulate;
}

} // namespace engine::test
