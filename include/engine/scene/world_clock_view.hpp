#pragma once

// Read-only views of the scene's world clock (ROADMAP P8.1, issue #173):
// the stable SDK surface a game module reads the time of day, the Sun and the
// day's events through. The clock itself — the WorldClock component, its
// system and its edits (R22.1, engine/scene/world_clock.hpp) — stays inside
// the engine; scenes, the editor, Lua `time` and the remote time.* methods
// set it.
//
// A module reads through its SystemContext's registry:
//
//   if (auto sun = engine::scene::read_sun(context.registry());
//       sun && sun->elevation_deg < -4.0F) { /* lamps on */ }
//
// Every value is the engine's own: the same numbers time.get reports.

#include <cstdint>
#include <optional>

#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

#include "engine/astro/time.hpp"

namespace engine::scene {

// The scene's clock as it stands (after the last tick or edit).
struct WorldClockView {
    entt::entity entity = entt::null; // the entity holding the clock
    bool         enabled = true; // false: the clock is stopped and drives nothing
    astro::UtcTime   utc{};    // the instant
    astro::CivilTime local{};  // local calendar date and time (UTC + utc_offset_min)
    double           local_hours = 0.0; // hours since local midnight, [0, 24)
    std::int32_t     utc_offset_min = 0;
    double           latitude_deg = 0.0;  // observer, geodetic, north
    double           longitude_deg = 0.0; // observer, east
    double           north_offset_deg = 0.0; // world rotation of compass north (0: north is -Z)
    double           time_scale = 1.0;    // clock seconds per simulated second
    // Simulated seconds one clock day lasts: 86400 / time_scale; infinite
    // while the clock is frozen (time_scale 0).
    double day_seconds = 86400.0;
    bool   fixed_day = false;  // the time of day wraps at local midnight
    bool   drives_sun = false; // the clock positions the scene's DirectionalLight
};

// The apparent Sun for the clock's observer, in world space.
struct SunView {
    glm::vec3 direction{0.0F, 1.0F, 0.0F}; // unit vector toward the Sun (the light travels along -direction)
    float     elevation_deg = 0.0F;        // apparent (refracted) elevation above the horizon
    float     azimuth_deg = 0.0F;          // compass bearing: 0 north, 90 east
    float     disc_visible = 0.0F;         // fraction of the solar disc above the horizon, [0, 1]
    float     illuminance_lux = 0.0F;      // extra-atmospheric, at normal incidence
};

// The clock's local calendar day: when the Sun rises, culminates and sets.
// An event is empty when it does not happen that local day.
struct DaylightView {
    astro::UtcTime                day_start{}; // local midnight
    std::optional<astro::UtcTime> sunrise;
    std::optional<astro::UtcTime> sunset;
    std::optional<astro::UtcTime> solar_noon;
    std::optional<astro::UtcTime> civil_dawn; // the Sun's centre at -6 degrees
    std::optional<astro::UtcTime> civil_dusk;
    bool   polar_day = false;   // the Sun never sets
    bool   polar_night = false; // the Sun never rises
    double day_length_h = 12.0; // sunrise to sunset; 24 / 0 on a polar day / night
};

// The scene's clock, or nullopt when the scene has none.
[[nodiscard]] std::optional<WorldClockView> read_world_clock(const entt::registry& registry);

// The Sun now, or nullopt without an enabled clock. Computed from the clock as
// it stands (its instant and observer), so an edit not yet applied is seen; a
// few hundred trigonometric terms, cheap enough to call every frame. The values
// equal the sky the clock derives on its next tick.
[[nodiscard]] std::optional<SunView> read_sun(const entt::registry& registry);

// Today's sunrise, sunset and twilight, or nullopt without an enabled clock.
// A few hundred ephemeris evaluations: call it once per local day (compare
// day_start) and keep the result in a component, not every frame.
[[nodiscard]] std::optional<DaylightView> read_daylight(const entt::registry& registry);

// Hours since local midnight of `t` at UTC + `utc_offset_min`, [0, 24): for
// sunrise / sunset in a DaylightView.
[[nodiscard]] double local_hours_of(astro::UtcTime t, std::int32_t utc_offset_min);

} // namespace engine::scene
