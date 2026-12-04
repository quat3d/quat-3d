// rts.map.bake / rts.map.status: the RTS map bake (ROADMAP G21.0b,
// docs/design/rts.md §4.5, §12), through the control surface shared with the
// Lua `rts.map` table (engine/scene/rts_map_api.hpp).

#include <nlohmann/json.hpp>

#include "engine/scene/rts_map_api.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

RpcResult to_rpc(scene::SimApiResult r) {
    if (r) return std::move(*r);
    switch (r.error().kind) {
    case scene::SimApiFailure::invalid: return bad_params(r.error().message);
    case scene::SimApiFailure::unavailable: return rpc_fail(rpc_code::unavailable, r.error().message);
    case scene::SimApiFailure::not_found: return rpc_fail(rpc_code::not_found, r.error().message);
    case scene::SimApiFailure::io: return rpc_fail(rpc_code::failed, r.error().message);
    }
    return rpc_fail(rpc_code::internal_error, r.error().message);
}

std::filesystem::path project_root(const Context& ctx) {
    return ctx.services.project_root ? ctx.services.project_root() : std::filesystem::path{};
}

} // namespace

void register_rts_map_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("rts.map.bake",
                      "Start baking the scene's terrain, static box colliders and (navmesh: true) navmesh into an "
                      "*.rtsmap the simulation reads, on a worker thread {path, origin?: [x, z], size?: [w, h], "
                      "navmesh?, radii_cm?: [4], max_slope_cm_per_m?}: {job, state, path, revision}. Poll "
                      "rts.map.job with the job id.",
                      [ctx](const Json& p) {
                          return to_rpc(scene::rts_map_bake(ctx->scene->registry(), p, project_root(*ctx),
                                                            ctx->services.rts_map_terrain, ctx->services.rts_map_jobs.get()));
                      });
    server.add_method("rts.map.job",
                      "A bake job's state {job}: {job, state: running|done|failed|cancelled, path, phase, "
                      "rows_done, rows_total, cancel_requested, result?, error?, scene_changed?}. rows are sector "
                      "rows of the current phase (gather, then bake).",
                      [ctx](const Json& p) {
                          return to_rpc(scene::rts_map_job(ctx->scene->registry(), p, project_root(*ctx),
                                                           ctx->services.rts_map_terrain, ctx->services.rts_map_jobs.get()));
                      });
    server.add_method("rts.map.cancel",
                      "Stop a running bake job at its next sector row {job}; the map file is left as it was. "
                      "Returns the job's state as rts.map.job.",
                      [ctx](const Json& p) {
                          return to_rpc(scene::rts_map_cancel(ctx->scene->registry(), p, project_root(*ctx),
                                                              ctx->services.rts_map_terrain,
                                                              ctx->services.rts_map_jobs.get()));
                      });
    server.add_method("rts.map.status",
                      "Read an *.rtsmap {path} and check it against the scene: the report fields of rts.map.job's "
                      "result plus {stale, stale_reason?}. The scene's gather is cached per scene revision, so "
                      "polling is cheap.",
                      [ctx](const Json& p) {
                          return to_rpc(scene::rts_map_status(ctx->scene->registry(), p, project_root(*ctx),
                                                              ctx->services.rts_map_terrain,
                                                              ctx->services.rts_map_jobs.get()));
                      });
}

} // namespace engine::remote::world
