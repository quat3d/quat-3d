// rts.map.bake / rts.map.status: the RTS map bake (ROADMAP G21.0b,
// docs/design/rts.md §4.5, §12), through the control surface shared with the
// Lua `rts.map` table (engine/scene/rts_map_api.hpp).

#include <nlohmann/json.hpp>

#include "engine/scene/rts_map_api.hpp"
#include "engine/scene/rts_map_job.hpp"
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
                      "Bake the scene's terrain, static box colliders and (navmesh: true) navmesh into an "
                      "*.rtsmap the simulation reads {path, origin?: [x, z], size?: [w, h], navmesh?, "
                      "radii_cm?: [4], max_slope_cm_per_m?, async?}: {path, width, height, origin, sectors, "
                      "portals, links, bytes, hash, source_hash, navmesh}; async: true returns {job, kind, state} "
                      "at once and the bake runs without blocking the frame (see rts.map.job).",
                      [ctx](const Json& p) {
                          return to_rpc(scene::rts_map_bake(ctx->scene->registry(), p, project_root(*ctx),
                                                            ctx->services.rts_map_terrain));
                      });
    server.add_method("rts.map.status",
                      "Read an *.rtsmap {path, async?} and check it against the scene: the same fields as "
                      "rts.map.bake plus {stale, stale_reason?}; async: true returns {job, kind, state}.",
                      [ctx](const Json& p) {
                          return to_rpc(scene::rts_map_status(ctx->scene->registry(), p, project_root(*ctx),
                                                              ctx->services.rts_map_terrain));
                      });
    server.add_method("rts.map.job",
                      "Report on an async rts.map.bake / rts.map.status {id, cancel?}: {id, kind, state: "
                      "loading | gathering | baking | done | failed | cancelled, path, progress: 0..1, "
                      "restarts, cancel_requested, result?, error?}; {} lists the jobs {jobs}. The last 16 "
                      "finished jobs are kept.",
                      [ctx](const Json& p) { return to_rpc(scene::rts_map_job(ctx->scene->registry(), p)); });
}

} // namespace engine::remote::world
