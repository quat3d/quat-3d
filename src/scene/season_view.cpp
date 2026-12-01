// Read-only season view — see include/engine/scene/season_view.hpp.

#include "engine/scene/season_view.hpp"

#include <entt/entity/registry.hpp>

#include "engine/scene/season.hpp"
#include "engine/weather/climate.hpp"

namespace engine::scene {

std::optional<SeasonView> read_season(const entt::registry& registry) {
    const entt::entity e = find_season(registry);
    if (e == entt::null) return std::nullopt;
    const SeasonState& s = registry.get<SeasonState>(e);
    const SeasonSample* smp = registry.try_get<SeasonSample>(e);
    if (!s.enabled || smp == nullptr) return std::nullopt;
    const weather::ClimateSample& climate = smp->climate;
    return SeasonView{
        .entity = e,
        .mode = s.mode,
        .year_phase = smp->year_phase,
        .year = smp->year,
        .season = dominant_season(smp->weights),
        .weights = smp->weights,
        .southern = smp->southern,
        .has_clock = smp->has_clock,
        .day_length_h = smp->day_length_h,
        .polar_day = smp->polar_day,
        .polar_night = smp->polar_night,
        // As season_report (season.get): the climate before the weather anomaly.
        .temperature_c = weather::air_temperature(climate, 0.0F, climate.cloud_cover),
        .mean_temperature_c = climate.mean_temperature_c,
        .precipitation_chance = climate.precipitation_chance,
        .cloud_cover = climate.cloud_cover,
    };
}

} // namespace engine::scene
