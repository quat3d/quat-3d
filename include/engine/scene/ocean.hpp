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

#include "engine/water/hull_buoyancy.hpp"
#include "engine/water/wake_foam.hpp"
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
    float     wake_foam = 1.0F;    // white water floating hulls leave (R16.3), 0..4 (0 = none)
    // ---- physics ----
    float density_kg_m3 = 1025.0F; // sea water
    int   physics_cascades = 2;    // cascades buoyancy samples (shortest waves left out)
};

// Floats a rigid body on the ocean (ROADMAP R16.2). The hull is a closed
// triangle mesh: the entity's collider (box, sphere or capsule, with the
// entity's scale, as the physics body is built) or, with hull = box, the box
// `half_extents` around the centre of mass. It is subdivided so its edges are
// at most about `resolution_m` long: every vertex samples the wave height of
// the deterministic CPU reference before each fixed physics tick (1/120 s).
// The forces follow Kerner (2015), integrated per triangle with the hull
// clipped at the waterline (engine/water/hull_buoyancy.hpp):
//  - hydrostatic pressure, rho g depth (`volume_scale` multiplies it: below
//    1 the hull sits deeper). A level box floats exactly at its Archimedes
//    draft, mass / (density * width * length);
//  - pressure drag on faces moving into the water (`pressure_drag`, a drag
//    coefficient), suction on faces moving away (`suction_drag`), and
//    viscous skin friction along the hull (ITTC 1957 line, x
//    `skin_friction`);
//  - added mass: the water a moving hull drags along, `added_mass` times
//    the displaced mass (0.5 is a deeply submerged sphere's exact value),
//    carried by the physics solver for each tick (PhysicsWorld::
//    set_added_mass) so every force on the body, contacts and joints
//    included, moves body and water together: (m + m_a) a = F. It is
//    isotropic (heave's value in every direction; Jolt has no anisotropic
//    mass): at the default 0.5 a floating body (rho V_sub ~ m) also carries
//    +50 % in surge and sway, where a ship's surge is ~5-10 %, and its roll
//    period grows by ~sqrt(1.5) = 22 %. Per-axis added mass is issue #457;
//  - linear and angular drag (1/s at full submersion, in proportion to the
//    submerged fraction), applied implicitly: the wave radiation damping
//    the pressure terms leave out, and stable at any setting.
// POD; the codec, the inspector, the scene JSON, Lua and remote components
// read and write it. BuoyancyRuntime (not serialised) caches the hull mesh.
enum class BuoyancyHull : std::uint8_t { collider, box };
struct Buoyancy {
    BuoyancyHull hull = BuoyancyHull::collider;
    glm::vec3    half_extents{0.5F}; // box hull, metres, body space
    float        resolution_m = 0.5F; // hull edge length (wave sampling), 0.02..50
    float        volume_scale = 1.0F; // hydrostatic pressure multiplier, 0..4
    float        pressure_drag = 1.0F; // drag coefficient of advancing faces, 0..10
    float        suction_drag = 0.5F;  // of receding faces, 0..10
    float        skin_friction = 1.0F; // x ITTC 1957 friction, 0..10
    float        added_mass = 0.5F;    // added mass / displaced mass, 0..2
    float        linear_drag = 1.0F;   // 1/s when fully submerged, 0..50
    float        angular_drag = 1.0F;  // 1/s when fully submerged, 0..50
    // R16.3: drag through the waves' moving water (their orbital velocity
    // from the CPU reference) instead of still water, and Kerner's slamming
    // on water entry (`slamming` multiplies it; `slam_accel_max`, m/s^2, is
    // the entry intensity that stops the hull's share of momentum outright).
    bool         wave_relative = true;
    float        slamming = 1.0F;        // 0..4
    float        slam_accel_max = 100.0F; // 1..10000
};

// A Buoyancy body's hull and its forces at the last physics tick (runtime,
// not serialised). The hull is rebuilt when its source changes.
struct BuoyancyRuntime {
    water::HullMesh hull;
    // What `hull` was built from: the physics body (a rebuilt body re-reads
    // the entity's scale, as its shape did) and the authored hull fields.
    struct Key {
        std::uint64_t world = 0; // PhysicsWorld::instance_id(): handles restart per world
        std::uint32_t body = 0xFFFFFFFFU;
        BuoyancyHull  kind = BuoyancyHull::collider;
        glm::vec3     half_extents{0.0F};
        std::uint8_t  collider_shape = 0xFF;
        glm::vec3     collider_half_extents{0.0F};
        float         resolution_m = 0.0F;
        bool operator==(const Key&) const = default;
    };
    Key             key;
    bool            built = false;
    // Each triangle's water entry at the last tick (slamming, R16.3); reset
    // with the hull.
    std::vector<water::HullSlamState> slam;
    water::HullForces forces; // the hull integral at the last tick
    glm::vec3       applied_force{0.0F};  // what reached the body, N
    glm::vec3       applied_torque{0.0F}; // N m
    // The hull's waterline at that tick as foam stamps (world xz, R16.3) and
    // the wave time they were made at (the frame drops stale ones).
    std::vector<water::WakeSegment> wake;
    double          wake_time_s = 0.0;
    float           added_mass = 0.0F;    // kg the solver carried that tick
    std::uint64_t   step = 0;             // PhysicsWorld::step_count() then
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
    water::HullScratch hull_scratch; // reused by every hull each tick
};

// What the renderer and physics evaluate: the resolved sea state.
struct OceanFrame {
    water::OceanSurfaceParams surface;
    float  sea_level = 0.0F;
    double time_s = 0.0;
    Ocean  look;
    // This frame's hull foam stamps (R16.3): the waterlines of the Buoyancy
    // bodies physics floated in the last tick (Ocean::wake_foam scales the
    // foam they make on the surface).
    water::WakeStamps wake;
};

// A bound on how far the waves move a surface point from the mean level
// (culling, and the GI classification's surface band): crests rise about Hs
// above the mean and choppy crests move sideways as far.
[[nodiscard]] float ocean_wave_extent_m(const OceanFrame& ocean);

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

// The water's orbital velocity (m/s) at the surface over world `xz`, at the
// current ocean time, from the CPU reference with every cascade (R16.3):
// what wave-relative buoyancy drags through. nullopt without an ocean.
[[nodiscard]] std::optional<std::vector<glm::vec3>> ocean_velocities_at(entt::registry& registry,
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
