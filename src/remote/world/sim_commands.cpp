// sim.status / step / speed / pause / hash / record / replay and
// units.spawn / query: the deterministic simulation (ROADMAP G21.0,
// docs/design/rts.md §12), through the control surface shared with the Lua
// `sim` and `units` tables (engine/scene/sim_api.hpp). sim.play / sim.stop
// (play mode) stay in app_commands.cpp.

#include <nlohmann/json.hpp>

#include "engine/core/path_confine.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/sim_api.hpp"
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

scene::SimPathResolver resolver(const Context& ctx) {
    if (!ctx.services.project_root) return {};
    return [root = ctx.services.project_root()](std::string_view relative) {
        return core::confine_to_root(root, relative);
    };
}

} // namespace

void register_sim_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("sim.status",
                      "The deterministic simulation: {running, tick, tick_hz, speed, paused, units, pending, "
                      "hash, seed, recording, replay}; {running: false} when the scene has none.",
                      [ctx](const Json& p) { return to_rpc(scene::sim_status(ctx->scene->registry(), p)); });
    server.add_method("sim.step", "Run {ticks = 1} (1..1000) simulation ticks now: {tick, hash}.",
                      [ctx](const Json& p) { return to_rpc(scene::sim_step(ctx->scene->registry(), p)); });
    server.add_method("sim.speed", "Set the simulation speed {factor} (1/16..16; ticks stay fixed): {speed}.",
                      [ctx](const Json& p) { return to_rpc(scene::sim_speed(ctx->scene->registry(), p)); });
    server.add_method("sim.pause", "Pause or resume the simulation's ticks {paused}: {paused, tick}.",
                      [ctx](const Json& p) { return to_rpc(scene::sim_pause(ctx->scene->registry(), p)); });
    server.add_method("sim.hash",
                      "State hashes from the history ring: {tick?} or {range: [a, b]} (at most 1000): "
                      "{hashes: [{tick, hash}], oldest_tick, tick}.",
                      [ctx](const Json& p) { return to_rpc(scene::sim_hash(ctx->scene->registry(), p)); });
    server.add_method("sim.record",
                      "Record a replay: {op: \"start\"}, then {op: \"stop\", path} writes it under the project: "
                      "{path, ticks, commands, bytes, start_tick, end_tick}.",
                      [ctx](const Json& p) {
                          return to_rpc(scene::sim_record(ctx->scene->registry(), p, resolver(*ctx)));
                      });
    server.add_method("sim.replay",
                      "Play a replay file {path, until_tick?, verify = true, mode = \"run\" | \"play\"}; run "
                      "verifies every tick's hash: {ok, tick, first_mismatch_tick, expected, actual}.",
                      [ctx](const Json& p) {
                          return to_rpc(scene::sim_replay(ctx->scene->registry(), p, resolver(*ctx)));
                      });
    server.add_method("units.spawn",
                      "Spawn simulation units through a command {def, team?, player?, positions: [[x, z]...] | "
                      "grid: {origin, cols, rows, spacing}, facing_deg?, radius?}: {tick, sequence, count}.",
                      [ctx](const Json& p) { return to_rpc(scene::units_spawn(ctx->scene->registry(), p)); });
    server.add_method("units.query",
                      "Read simulation units {team?, player?, def?, ids?, region?: {rect} | {circle}, after?, "
                      "limit?}: {tick, total, units: [{sim_id, id, def, team, player, pos, vel, facing_deg, "
                      "radius}], next_after}.",
                      [ctx](const Json& p) { return to_rpc(scene::units_query(ctx->scene->registry(), p)); });
}

} // namespace engine::remote::world
