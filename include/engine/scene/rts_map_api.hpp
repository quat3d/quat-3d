#pragma once

// The control surface of the RTS map bake (ROADMAP G21.0b, docs/design/rts.md
// §4.5, §12), shared by the remote `rts.map.*` methods and the Lua
// `rts.map` table: JSON parameters in, a JSON report out, errors that name
// the field. The terrain and the navmesh live in the application layer, so
// the application supplies them through a provider.

#include <filesystem>
#include <functional>
#include <vector>

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/nav/navmesh.hpp"
#include "engine/scene/navigation.hpp"
#include "engine/scene/sim_api.hpp"

namespace engine::scene {

// What the bake reads from the running application. The pointers stay valid
// for the duration of one call (the main thread calls it synchronously).
struct RtsMapTerrain {
    std::vector<NavTerrainTile> tiles;     // empty when the scene has no terrain
    const nav::NavMesh* navmesh = nullptr; // the baked navmesh, if any
};
using RtsMapTerrainProvider = std::function<RtsMapTerrain()>;

// {path, origin?: [x, z], size?: [w, h], navmesh?: bool, radii_cm?: [4],
// max_slope_cm_per_m?} -> {path, width, height, origin, sectors, portals,
// links, bytes, hash, source_hash}: bakes the scene into the project-relative
// `path` (*.rtsmap), replacing the file. Paths are confined to `project_root`
// without following links out of it (core::write_confined / read_confined).
[[nodiscard]] SimApiResult rts_map_bake(entt::registry& registry, const nlohmann::json& params,
                                        const std::filesystem::path& project_root, const RtsMapTerrainProvider& terrain);
// {path} -> {path, width, height, origin, sectors, portals, links, bytes,
// hash, source_hash, stale, stale_reason?}: reads the file and re-gathers the
// scene with the settings it was baked with.
[[nodiscard]] SimApiResult rts_map_status(entt::registry& registry, const nlohmann::json& params,
                                          const std::filesystem::path& project_root, const RtsMapTerrainProvider& terrain);

} // namespace engine::scene
