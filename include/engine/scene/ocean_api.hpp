#pragma once

// The ocean's control surface (ROADMAP R16.1, R16.2), shared by the remote ocean.*
// commands (src/remote/world/ocean_commands.cpp) and the Lua `ocean` table
// (src/script/api/ocean.cpp), so both validate and report alike. The reply
// shapes are docs/remote-control.md "Ocean".

#include <expected>

#include <entt/entity/fwd.hpp>
#include <nlohmann/json_fwd.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {

class Scene;

// ocean.get: the ocean's codec fields plus `in_scene`, `entity`,
// `sea_level` (world y), `time_s` (the wave clock), and the resolved sea
// state: `effective_wind_speed` / `effective_wind_dir_deg` (from the weather
// when wind_from_weather), `significant_height_m` (4 sqrt of the spectrum's
// variance) and `peak_period_s`. Without an ocean: the default fields with
// `in_scene` false.
[[nodiscard]] nlohmann::json ocean_report(const entt::registry& registry);

// ocean.set: the codec fields plus `sea_level` (moves the ocean entity to
// that world height). Decoded strictly, applied all or nothing. Creates the
// ocean (an entity named "ocean") when the scene has none.
[[nodiscard]] std::expected<void, core::Error> set_ocean(Scene& scene, const nlohmann::json& params);

// ocean.height: {x, z} or {points: [[x, z], ...]} (at most 1024) ->
// {height} or {heights: [...]}: the water surface's world y from the CPU
// reference (what buoyancy floats on) at the current wave time.
[[nodiscard]] std::expected<nlohmann::json, core::Error> ocean_heights(Scene& scene,
                                                                       const nlohmann::json& params);

// ocean.velocity (R16.3): the same points as ocean.height -> {velocity:
// [x, y, z]} or {velocities: [...]}: the water's orbital velocity (m/s) at
// the surface there, from the CPU reference wave-relative buoyancy drags
// through, at the current wave time.
[[nodiscard]] std::expected<nlohmann::json, core::Error> ocean_velocities(Scene& scene,
                                                                          const nlohmann::json& params);

// ocean.buoyancy: what the water did to `e`'s Buoyancy body at the last
// physics tick (R16.2): `simulated` (false until a tick floated it), `step`,
// `hull` {triangles, vertices, volume_m3, area_m2, length_m},
// `submerged_volume_m3`, `submerged_fraction`, `wetted_area_m2`,
// `centre_of_buoyancy` (world), `hydrostatic_force`, `drag_force` (with
// `slamming_force`, its water-entry part), `water_velocity` (the waves'
// mean orbital velocity over the wetted hull, R16.3),
// `added_mass_kg` (what the solver carried that tick) and the `force` /
// `torque` applied to the body. Fails when
// `e` has no buoyancy component.
[[nodiscard]] std::expected<nlohmann::json, core::Error> buoyancy_report(const entt::registry& registry,
                                                                         entt::entity e);

} // namespace engine::scene
