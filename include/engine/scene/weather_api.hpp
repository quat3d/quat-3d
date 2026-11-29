#pragma once

// The weather's control surface (ROADMAP R13.1 / R13.2), shared by the remote
// weather.* commands (src/remote/world/weather_commands.cpp) and the Lua
// `weather` table (src/script/script_api_weather.cpp), so both validate and
// report alike. The reply shape is docs/remote-control.md "Weather".

#include <cstdint>
#include <expected>

#include <entt/entity/fwd.hpp>
#include <nlohmann/json_fwd.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {

class Scene;
struct LightningRequest;

inline constexpr double k_max_weather_transition_s = 3600.0;

// The scene's weather entity's state as the codec writes it, `present`,
// `entity`, and the running transition (`transition`: duration_s,
// elapsed_s, target) when one is. Without weather: the defaults, present
// false.
[[nodiscard]] nlohmann::json weather_report(const entt::registry& registry);

// weather.set: merges weather fields, decoded strictly and applied all or
// nothing, creating the weather entity if needed. `reset: true` starts from
// the defaults; `transition_s: s` (0..3600) eases the named fields (every
// field after a reset) from where they are over s seconds of simulated time
// (WeatherTransition) instead of setting them at once. Setting at once
// cancels a running transition. Returns the weather entity.
[[nodiscard]] std::expected<entt::entity, core::Error> set_weather(Scene& scene,
                                                                   const nlohmann::json& params);

// weather.strike: a lightning strike on the next rendered frame.
void request_lightning(entt::registry& registry, const LightningRequest& request);

// A seed for a strike asked for without one: a different bolt each call
// (the same seed repeats a bolt).
[[nodiscard]] std::uint32_t fresh_lightning_seed();

} // namespace engine::scene
