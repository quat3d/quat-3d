#pragma once

// Ocean — the scene's open sea (ROADMAP R16.1), one per scene. The entity's
// world position sets the sea level (its y; x and z do not move the waves,
// which live in world space). The sea state feeds the FFT ocean: the GPU
// renders it (renderer OceanPass) and the deterministic CPU reference in
// engine/water floats bodies carrying Buoyancy, through the same spectrum.
//
// With `wind_from_weather` the wind comes from the scene's WeatherState (its
// 10 m wind speed and heading), quantised (k_ocean_wind_step_ms,
// k_ocean_wind_step_deg) so a slowly turning wind rebuilds the spectrum only
// every few seconds; otherwise from `wind_speed` / `wind_dir_deg`.
//
// POD; the codec, the inspector, ocean.* remote commands and the Lua `ocean`
// table read and write its fields. OceanRuntime (not serialised) holds the
// clock and the CPU reference.

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/water/ocean_prefetch.hpp"
#include "engine/water/ocean_reference.hpp"

namespace engine::physics {
class PhysicsWorld;
}

namespace engine::scene {

inline constexpr float k_ocean_wind_step_ms = 0.25F;
inline constexpr float k_ocean_wind_step_deg = 1.0F;

struct Ocean {
    bool enabled = true;
    // ---- sea state ----
    bool          wind_from_weather = true;
    float         wind_speed = 10.0F;      // m/s at 10 m (without weather)
    float         wind_dir_deg = 35.0F;    // heading the wind blows toward (+X toward +Z)
    float         fetch_km = 100.0F;       // open water the wind has blown over
    float         depth_m = 1000.0F;       // water depth (shallow water damps long waves)
    float         peak_enhancement = 3.3F; // JONSWAP gamma, 1..7
    float         swell = 0.0F;            // 0 wind sea .. 1 long-crested swell
    float         amplitude = 1.0F;        // multiplier on the wave height
    float         choppiness = 0.9F;       // horizontal displacement: sharper crests
    std::uint32_t seed = 1;
    // ---- discretisation ----
    std::uint32_t resolution = 256;                  // FFT size per cascade (64, 128, 256)
    glm::vec3     cascade_m{500.0F, 85.0F, 15.0F};   // patch sizes, decreasing
    // ---- look ----
    glm::vec3 absorption{0.40F, 0.075F, 0.035F}; // /m, per channel (red is absorbed first)
    glm::vec3 scattering{0.004F, 0.010F, 0.012F}; // /m, in-water single scattering
    float     subsurface = 1.0F;  // light through thin wave crests
    float     foam = 1.0F;        // whitecap coverage multiplier (0 = none)
    float     foam_decay_s = 2.5F; // seconds a whitecap takes to fade to 1/e
    float     roughness = 0.03F;   // sub-texel wave slope roughness (GGX alpha^0.5)
    // ---- physics ----
    float density_kg_m3 = 1025.0F; // sea water
    int   physics_cascades = 2;    // cascades buoyancy samples (shortest waves left out)
};

// Floats a rigid body on the ocean. The hull is the box `half_extents` around
// the body's centre of mass, in body space (independent of the collider),
// cut into `samples` x 2 x `samples` cells: each cell's submerged fraction
// displaces water at its centre (Archimedes), and each cell's velocity
// through still water is damped (linear drag: `drag` per second for a fully
// submerged hull, in proportion to the submerged fraction). Forces are
// evaluated before every fixed physics tick (1/120 s) on the CPU reference.
// A level box floats exactly at draft = mass / (density * width * length).
struct Buoyancy {
    glm::vec3 half_extents{0.5F};
    int       samples = 4;        // cells per horizontal axis (1..8)
    float     drag = 1.0F;        // 1/s: velocity damping when fully submerged
    float     volume_scale = 1.0F; // hull volume multiplier (< 1 hulls sit deeper)
};

// The ocean's clock and CPU reference (runtime, not serialised). The
// reference is immutable once built (a sea-state change builds a new one),
// so the prefetch worker can read it while the main thread moves on.
struct OceanRuntime {
    double time_s = 0.0;           // wave time, wrapped to k_ocean_repeat_s
    // Physics ran this frame (with or without a tick): it owns time_s, which
    // advances by its fixed ticks only (ocean_buoyancy_step).
    bool   physics_clock = false;
    // Simulated time physics has not stepped yet (PhysicsWorld::pending_time):
    // the frame draws the waves at time_s + this, physics samples time_s.
    float  render_lead_s = 0.0F;
    std::shared_ptr<const water::OceanReference> reference;
    std::shared_ptr<water::OceanSnapshot>        snapshot; // queries (ocean_height_at)
    std::shared_ptr<const water::OceanReference> snapshot_reference; // what `snapshot` was prepared from
    std::shared_ptr<water::OceanPrefetcher>      prefetch; // buoyancy, one tick ahead
};

// What the renderer and physics evaluate: the resolved sea state.
struct OceanFrame {
    water::OceanSurfaceParams surface;
    float  sea_level = 0.0F;
    double time_s = 0.0;
    Ocean  look;
};

[[nodiscard]] entt::entity find_ocean(const entt::registry& registry);

// The surface parameters of `ocean`, wind resolved from `weather_speed` /
// `weather_dir_deg` (when present and wind_from_weather) and quantised.
[[nodiscard]] water::OceanSurfaceParams ocean_surface(const Ocean& ocean,
                                                      std::optional<glm::vec2> weather_wind);

// The enabled ocean's frame state, or nullopt without one.
[[nodiscard]] std::optional<OceanFrame> frame_ocean(const entt::registry& registry);

// The surface elevation (world y) at world `xz` and the current ocean time,
// from the CPU reference with every cascade; nullopt without an ocean.
// Scripts, tools and tests query it; it costs a few column transforms.
[[nodiscard]] std::optional<float> ocean_height_at(entt::registry& registry, glm::vec2 xz);
// The same for many points at once (one evaluation of the reference).
[[nodiscard]] std::optional<std::vector<float>> ocean_heights_at(entt::registry& registry,
                                                                 std::span<const glm::vec2> xz);

// Scene tick: keeps OceanRuntime in step with the Ocean (rebuilds the CPU
// spectra when the sea state changes) and advances the clock by `dt` unless
// physics ran this frame (ocean_physics_frame).
void ocean_system(entt::registry& registry, float dt);

// Called by physics_system every frame it steps the world, after the step
// (whether or not a fixed tick ran): physics owns the ocean clock this frame,
// so the wave time stays the simulated physics time at any frame rate.
// `pending_s` is the time not stepped yet (PhysicsWorld::pending_time), the
// lead the frame draws the waves with.
void ocean_physics_frame(entt::registry& registry, float pending_s);

// One fixed physics tick (called before the tick from physics_system): the
// buoyancy and drag of every Buoyancy body on the ocean at the clock's time,
// applied for that tick; then advances the clock by the tick and has the
// prefetch worker prepare the next tick's surface (OceanPrefetcher).
void ocean_buoyancy_step(entt::registry& registry, physics::PhysicsWorld& world, float step_dt);

} // namespace engine::scene
