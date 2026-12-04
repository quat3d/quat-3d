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
#include "engine/scene/rts_map_jobs.hpp"
#include "engine/scene/sim_api.hpp"

namespace engine::scene {

// What the bake reads from the running application. The pointers stay valid
// for the duration of one call (the main thread calls it synchronously); a
// bake copies what it needs before it returns.
struct RtsMapTerrain {
    std::vector<NavTerrainTile> tiles;     // empty when the scene has no terrain
    const nav::NavMesh* navmesh = nullptr; // the baked navmesh, if any
};
using RtsMapTerrainProvider = std::function<RtsMapTerrain()>;

// {path, origin?: [x, z], size?: [w, h], navmesh?: bool, radii_cm?: [4],
// max_slope_cm_per_m?} -> {job, state: "running", path, revision}: snapshots
// the scene and bakes it on a worker into the project-relative `path`
// (*.rtsmap), replacing the file when it finishes; the frame does not wait.
// Poll the job with rts_map_job. Paths are confined to `project_root`
// without following links out of it (core::write_confined / read_confined).
[[nodiscard]] SimApiResult rts_map_bake(entt::registry& registry, const nlohmann::json& params,
                                        const std::filesystem::path& project_root,
                                        const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs);
// {job} -> {job, state: running|done|failed|cancelled, path, phase:
// gather|bake, rows_done, rows_total (sector rows of the phase),
// cancel_requested, result?: the bake's report {path, width, height, origin,
// sectors, portals, links, bytes, hash, source_hash, navmesh}, error?,
// scene_changed? (done: the scene's bake inputs differ from the snapshot the
// job baked, so the file is stale already)}.
[[nodiscard]] SimApiResult rts_map_job(entt::registry& registry, const nlohmann::json& params,
                                       const std::filesystem::path& project_root,
                                       const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs);
// {job} -> the job's state as rts_map_job, after asking a running job to stop
// at its next row (the file is left as it was).
[[nodiscard]] SimApiResult rts_map_cancel(entt::registry& registry, const nlohmann::json& params,
                                          const std::filesystem::path& project_root,
                                          const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs);
// {path} -> {path, width, height, origin, sectors, portals, links, bytes,
// hash, source_hash, stale, stale_reason?}: reads the file and compares its
// source hash with the scene's. The scene's gather is cached per scene
// revision (the colliders, heightmaps and navmesh as they are now), so
// polling this does not re-gather an unchanged scene.
[[nodiscard]] SimApiResult rts_map_status(entt::registry& registry, const nlohmann::json& params,
                                          const std::filesystem::path& project_root,
                                          const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs);

} // namespace engine::scene
