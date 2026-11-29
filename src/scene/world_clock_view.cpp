// Read-only world clock views — see include/engine/scene/world_clock_view.hpp.

#include "engine/scene/world_clock_view.hpp"

#include <limits>

#include <entt/entity/registry.hpp>

#include "engine/astro/events.hpp"
#include "engine/astro/sky_state.hpp"
#include "engine/scene/world_clock.hpp"

namespace engine::scene {

namespace {

[[nodiscard]] const WorldClock* enabled_clock(const entt::registry& registry, entt::entity& out) {
    out = find_world_clock(registry);
    if (out == entt::null) return nullptr;
    const WorldClock& clock = registry.get<WorldClock>(out);
    return clock.enabled ? &clock : nullptr;
}

} // namespace

double local_hours_of(astro::UtcTime t, std::int32_t utc_offset_min) {
    const std::int64_t into = t.ns - astro::local_midnight(t, utc_offset_min).ns;
    return static_cast<double>(into) * 1e-9 / 3600.0;
}

std::optional<WorldClockView> read_world_clock(const entt::registry& registry) {
    const entt::entity e = find_world_clock(registry);
    if (e == entt::null) return std::nullopt;
    const WorldClock& c = registry.get<WorldClock>(e);
    return WorldClockView{
        .entity = e,
        .enabled = c.enabled,
        .utc = c.utc,
        .local = astro::civil_from_utc(c.utc, c.utc_offset_min),
        .local_hours = local_hours_of(c.utc, c.utc_offset_min),
        .utc_offset_min = c.utc_offset_min,
        .latitude_deg = c.latitude_deg,
        .longitude_deg = c.longitude_deg,
        .north_offset_deg = c.north_offset_deg,
        .time_scale = c.time_scale,
        .day_seconds = c.time_scale > 0.0 ? 86400.0 / c.time_scale : std::numeric_limits<double>::infinity(),
        .fixed_day = c.fixed_day,
        .drives_sun = c.drive_sun,
    };
}

std::optional<SunView> read_sun(const entt::registry& registry) {
    entt::entity      e = entt::null;
    const WorldClock* c = enabled_clock(registry, e);
    if (c == nullptr) return std::nullopt;
    // The sky apply_world_clock() derived, while it is still of this instant.
    const astro::SkyState* cached = registry.try_get<astro::SkyState>(e);
    const astro::SkyState  sky = cached != nullptr && cached->julian_date_ut == astro::julian_date_ut(c->utc)
                                     ? *cached
                                     : astro::compute_sky_state(c->utc, observer_of(*c));
    return SunView{.direction = sky.sun_direction,
                   .elevation_deg = sky.sun_elevation_deg,
                   .azimuth_deg = sky.sun_azimuth_deg,
                   .disc_visible = sky.sun_disc_visible,
                   .illuminance_lux = sky.sun_illuminance_lux};
}

std::optional<DaylightView> read_daylight(const entt::registry& registry) {
    entt::entity      e = entt::null;
    const WorldClock* c = enabled_clock(registry, e);
    if (c == nullptr) return std::nullopt;
    const DayAlmanac day = day_almanac(*c);
    return DaylightView{.day_start = day.day_start,
                        .sunrise = day.sunrise,
                        .sunset = day.sunset,
                        .solar_noon = day.solar_noon,
                        .civil_dawn = day.civil_dawn,
                        .civil_dusk = day.civil_dusk,
                        .polar_day = day.polar_day,
                        .polar_night = day.polar_night,
                        .day_length_h = daylight_hours(day)};
}

} // namespace engine::scene
