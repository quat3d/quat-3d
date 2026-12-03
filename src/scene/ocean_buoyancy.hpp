#pragma once

// Hull buoyancy of every Buoyancy body for one fixed physics tick (ROADMAP
// R16.2), called by ocean_buoyancy_step (ocean.cpp) with the tick's surface.
// Private to engine_scene.

#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/water/ocean_prefetch.hpp"

namespace engine::physics {
class PhysicsWorld;
}

namespace engine::scene {

struct Ocean;
struct OceanRuntime;

// Samples `snap` (the surface at the tick's time, `level` its sea level)
// under every hull vertex, applies the hull forces for `step_dt` and appends
// the region each body will sample next tick to `regions`.
void float_bodies(entt::registry& registry, physics::PhysicsWorld& world, const Ocean& ocean,
                  OceanRuntime& runtime, water::OceanSnapshot& snap, float level, float step_dt,
                  std::vector<water::OceanPrefetcher::Region>& regions);

} // namespace engine::scene
