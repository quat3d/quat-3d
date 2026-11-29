// Change reporting for the environment (A11.2): the world clock, its sun
// light, the season (and its climate) and the weather move together. The
// control writes — time.set / time.skip, season.set and weather.set, and the
// Lua tables that share their control surface — write those directly rather
// than through the codec, and so do the editor's environment panels.

#include <entt/entity/registry.hpp>

#include "engine/scene/scene_changes.hpp"
#include "engine/scene/season.hpp"
#include "engine/scene/sun_source.hpp"
#include "engine/scene/world_clock.hpp"
#include "engine/weather/climate.hpp"
#include "engine/weather/weather_state.hpp"

namespace engine::scene {

std::vector<EnvironmentPart> environment_parts(const entt::registry& registry) {
    std::vector<EnvironmentPart> parts;
    const auto add = [&](entt::entity e, std::string_view component) {
        if (e != entt::null) parts.push_back({e, component});
    };
    add(find_world_clock(registry), "world_clock");
    add(sun_light_entity(registry), "dir_light");
    const entt::entity season = find_season(registry);
    add(season, "season");
    if (season != entt::null && registry.all_of<weather::Climate>(season)) add(season, "climate");
    add(weather::find_weather(registry), "weather");
    return parts;
}

void mark_environment_changed(entt::registry& registry) {
    for (const EnvironmentPart& p : environment_parts(registry)) {
        mark_component_changed(registry, p.entity, p.component);
    }
}

} // namespace engine::scene
