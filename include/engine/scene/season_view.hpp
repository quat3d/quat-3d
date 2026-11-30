#pragma once

// Read-only view of the scene's season (ROADMAP P8.1, issue #173): the stable
// SDK surface a game module reads where the year is, which season dominates
// and the climate's temperature through. The season itself — the SeasonState
// component, its system and its edits (R25.1, engine/scene/season.hpp) —
// stays inside the engine; scenes, the editor, Lua `season` and the remote
// season.* methods set it.
//
// A module reads through its SystemContext's registry:
//
//   if (auto s = engine::scene::read_season(context.registry());
//       s && s->season == engine::scene::Season::winter) { /* stay indoors */ }
//
// Every value is the engine's own: the same numbers season.get reports.

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>

namespace engine::scene {

// The astronomical seasons of the observer's hemisphere.
enum class Season : std::uint8_t { spring, summer, autumn, winter };
inline constexpr std::array<std::string_view, 4> k_season_names = {"spring", "summer", "autumn",
                                                                   "winter"};

// clock: the year follows the world clock's Sun; independent: it runs at its
// own rate; manual: it holds.
enum class SeasonMode : std::uint8_t { clock, independent, manual };

// Year phase in [0, 1): 0 the local spring equinox, 0.25 the summer solstice,
// 0.5 the autumn equinox, 0.75 the winter solstice.
// The phase of the middle of each season (0.125, 0.375, 0.625, 0.875).
[[nodiscard]] double season_centre(Season season);
// spring, summer, autumn, winter at `phase`: Hann windows one season wide
// centred on each season's middle; they overlap pairwise and sum to 1.
[[nodiscard]] std::array<float, 4> season_weights(double phase);
// The season with the largest weight (the first on a tie).
[[nodiscard]] Season dominant_season(const std::array<float, 4>& weights);

// The scene's season as derived on the last tick or edit.
struct SeasonView {
    entt::entity entity = entt::null; // the entity holding the season
    SeasonMode   mode = SeasonMode::clock;
    double       year_phase = 0.0;
    std::int32_t year = 0;           // the season year (calendar year of its spring equinox)
    Season       season = Season::spring; // the dominant season
    std::array<float, 4> weights{};  // season_weights(year_phase)
    bool  southern = false;          // the clock's observer is south of the equator
    bool  has_clock = false;         // an enabled world clock gives the day length
    // Sunrise to sunset (12 without a clock), as of the season's last
    // derivation (its tick or edit): a clock edit since then is not reflected
    // until the season runs again (read_daylight reads the clock directly).
    float day_length_h = 12.0F;
    bool  polar_day = false;
    bool  polar_night = false;
    // The climate now (the time of day included when there is a clock), as
    // season.get's `climate`: before the day's weather anomaly.
    float temperature_c = 0.0F;      // air temperature
    float mean_temperature_c = 0.0F; // the day's mean
    float precipitation_chance = 0.0F;
    float cloud_cover = 0.0F;
};

// The enabled season, or nullopt when the scene has none, it is disabled, or
// it has not been derived yet (it is on the first tick or edit).
[[nodiscard]] std::optional<SeasonView> read_season(const entt::registry& registry);

} // namespace engine::scene
