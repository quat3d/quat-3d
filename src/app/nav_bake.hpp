#pragma once

// Navmesh baking for the `game` executable (app layer): gathers the static,
// walkable world — the terrain (streamed tiles or the single editing tile)
// plus static box colliders — and runs Recast. Shared by the editor's
// Physics panel and the remote nav.bake command.

#include <expected>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/nav/navmesh.hpp"
#include "engine/scene/navigation.hpp"
#include "engine/scene/rts_map_api.hpp"

namespace engine::terrain {
class TerrainStreamer;
struct Heightmap;
} // namespace engine::terrain

namespace quat::app {

// The terrain tiles baking reads: every loaded streamer tile or the single
// heightmap, and none without a Terrain entity (a heightmap left over from a
// deleted terrain must not be baked, audit N3). `anchor` as in bake_navmesh.
[[nodiscard]] std::vector<engine::scene::NavTerrainTile>
collect_terrain_tiles(entt::registry& registry, const engine::terrain::TerrainStreamer* streamer,
                      const engine::terrain::Heightmap* heightmap, const glm::vec3& anchor);

// What rts.map.bake / rts.map.status read (G21.0b): the tiles above and the
// baked navmesh (null or invalid when there is none).
[[nodiscard]] engine::scene::RtsMapTerrain
rts_map_terrain(entt::registry& registry, const engine::terrain::TerrainStreamer* streamer,
                const engine::terrain::Heightmap* heightmap, const glm::vec3& anchor,
                const engine::nav::NavMesh* navmesh);

// `streamer` (streamed world, may be null) takes precedence over `heightmap`
// (single tile, may be null or invalid); `anchor` is the Terrain entity's
// world position. Blocking.
[[nodiscard]] std::expected<engine::nav::NavMesh, engine::core::Error>
bake_navmesh(entt::registry& registry, const engine::terrain::TerrainStreamer* streamer,
             const engine::terrain::Heightmap* heightmap, const glm::vec3& anchor);

} // namespace quat::app
