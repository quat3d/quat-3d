#pragma once

// Baking an *.rtsmap from the scene (ROADMAP G21.0b, docs/design/rts.md §4.5,
// §6.1). The float world (terrain heightmaps, static box colliders and,
// optionally, the navmesh) is quantised once into engine/sim/rts_map.hpp's
// integer sources; everything after that is integer, so the simulation never
// sees a float. The stale check re-gathers the sources and compares hashes
// (the sources are integers, so unchanged terrain gives an identical hash).
//
// How a cell is decided (cell centres, 1 m cells):
//   - ground height: the terrain heightmap at the centre, in whole
//     centimetres (a cell no tile covers is blocked while a terrain exists);
//     with no terrain the ground is flat at y = 0;
//   - a static box collider blocks the cell when the vertical line through
//     the centre meets it between 0.5 m and 1.5 m above the ground (so a
//     kerb does not block and an overhead beam does not either);
//   - with a navmesh, a cell whose centre lies more than 0.75 m (half a cell
//     diagonal plus a margin) from the nearest walkable polygon is blocked,
//     so the grid and the navmesh agree on what is walkable.
// Steepness and the size classes follow in bake_rts_map.
//
// The stale check is exact on one platform only: the sources are integers,
// but they come from float sampling (heightmap interpolation, matrix
// inverses, rounding), which a different compiler, CPU or FMA contraction can
// change by a centimetre. A map is baked from, and checked against, the same
// build; what lockstep peers compare is the file's hash, never a re-gather.

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/nav/navmesh.hpp"
#include "engine/scene/navigation.hpp"
#include "engine/sim/rts_map.hpp"

namespace engine::scene {

struct RtsMapBakeSettings {
    // The map's minimum corner on the ground plane (world x, z, metres,
    // rounded down to a whole metre) and its size in cells. Left out, they
    // come from the terrain tiles' union (rounded inward to whole metres);
    // a scene without terrain must give them.
    std::optional<glm::vec2> origin;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    sim::RtsMapBakeParams params;
    // Optional agreement with the navmesh. Only the scene-reading overloads
    // look at it; the RtsMapWorld overloads use the snapshot's navmesh.
    const nav::NavMesh* navmesh = nullptr;
};

// A self-contained copy of everything a bake reads (the terrain tiles'
// heights, the static box colliders, a navmesh snapshot), taken on the main
// thread so a worker can gather and bake while the scene keeps changing
// (G21.0b.3). Nothing in it points into the scene.
struct RtsMapWorld;

// Copies the scene's bake inputs. Main thread.
[[nodiscard]] std::shared_ptr<RtsMapWorld> snapshot_rts_map_world(entt::registry& registry,
                                                                  std::span<const NavTerrainTile> terrain,
                                                                  const nav::NavMesh* navmesh);

// A hash of the scene's bake inputs: it changes when a collider moves, a
// heightmap is edited or the navmesh is rebuilt. Cheap (no copy): it is how
// rts.map.status knows its cached gather is still current. Equal to the
// snapshot's revision when taken over the same state.
[[nodiscard]] std::uint64_t rts_map_world_revision(entt::registry& registry, std::span<const NavTerrainTile> terrain,
                                                   const nav::NavMesh* navmesh);
[[nodiscard]] std::uint64_t rts_map_world_revision(const RtsMapWorld& world);

// Quantises a snapshot into the bake's integer sources. Safe on a worker
// thread; `progress` (optional) reports sector rows and can cancel (the error
// then says sim::k_rts_bake_cancelled).
[[nodiscard]] std::expected<sim::RtsMapSource, core::Error>
gather_rts_map_source(const RtsMapWorld& world, const RtsMapBakeSettings& settings,
                      sim::RtsMapBakeProgress* progress = nullptr);

// Quantises the scene into the bake's integer sources (a snapshot, then the
// overload above): main thread, blocking.
[[nodiscard]] std::expected<sim::RtsMapSource, core::Error>
gather_rts_map_source(entt::registry& registry, std::span<const NavTerrainTile> terrain,
                      const RtsMapBakeSettings& settings);

// gather_rts_map_source + sim::bake_rts_map.
[[nodiscard]] std::expected<sim::RtsMap, core::Error>
bake_scene_rts_map(entt::registry& registry, std::span<const NavTerrainTile> terrain,
                   const RtsMapBakeSettings& settings);

} // namespace engine::scene
