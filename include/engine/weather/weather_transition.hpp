#pragma once

// Eased weather transitions (ROADMAP R13.2).
//
// A WeatherTransition component on the weather entity moves the named
// fields of its WeatherState from where they were to a target over a
// duration of simulated time, eased in and out (smoothstep: no jump in the
// rate at either end, as weather fronts arrive). weather_system advances it
// before the accumulation step and removes it when it completes; setting
// new weather mid-way starts a new transition from wherever the old one had
// got to. Runtime state: scene files do not store it.
//
//   numbers        interpolate (the wind heading along the shorter arc);
//   accumulate     takes the target at the start;
//   type           switches at the midpoint, while the falling mix
//                  (transition_snow_share) blends rain into snow through
//                  sleet over the whole transition;
//   wetness, snow  only when the target names them — otherwise rain, snow,
//                  melt and drying keep accumulating them as usual.

#include <bitset>
#include <cstdint>

#include <entt/entity/fwd.hpp>

#include "engine/weather/weather_state.hpp"

namespace engine::weather {

inline constexpr std::size_t k_max_weather_fields = 32;
using WeatherFieldMask = std::bitset<k_max_weather_fields>; // by weather_fields() index

struct WeatherTransition {
    WeatherState     from{};
    WeatherState     to{};
    WeatherFieldMask fields{}; // which fields move (by weather_fields() index)
    float            duration_s = 0.0F;
    float            elapsed_s = 0.0F;
};

// The ease of a transition `t` (0..1) of the way through (smoothstep).
[[nodiscard]] float weather_ease(float t);

// How far `transition` has got (eased, 0..1).
[[nodiscard]] float transition_progress(const WeatherTransition& transition);

// `from` blended toward `to` by `eased` over the fields in `mask`; other
// fields keep `from`'s values.
[[nodiscard]] WeatherState blend_weather(const WeatherState& from, const WeatherState& to,
                                         const WeatherFieldMask& mask, float eased);

// Starts a transition of `fields` from `current` to `target` over
// `duration_s` (<= 0: the target applies at once and no transition is
// returned with a duration).
[[nodiscard]] WeatherTransition make_transition(const WeatherState& current,
                                                const WeatherState& target,
                                                const WeatherFieldMask& fields, float duration_s);

// Advances `transition` by `dt` and writes the blended fields into `state`.
// Returns true once it has completed (the state then holds the target).
bool advance_transition(WeatherState& state, WeatherTransition& transition, float dt);

// The snow share of the falling precipitation (precipitation.hpp
// snow_share) for `state`, blended across a transition when one changes the
// type or the temperature.
[[nodiscard]] float transition_snow_share(const WeatherState& state,
                                          const WeatherTransition* transition);

// The scene's falling mix: the weather's (and its transition's) snow share;
// rain without weather.
[[nodiscard]] float frame_snow_share(const entt::registry& registry);

} // namespace engine::weather
