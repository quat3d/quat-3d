#pragma once

// The control surface of the deterministic simulation (ROADMAP G21.0,
// docs/design/rts.md §12), shared by the remote `sim.*` / `units.*` methods
// and the Lua `sim` / `units` tables: JSON parameters in, a JSON report
// out, with precise errors naming the field. Every change to the sim goes
// through a command (units.spawn submits one); sim.step / sim.pause /
// sim.speed only decide when ticks run.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {

enum class SimApiFailure : std::uint8_t {
    invalid,     // a parameter is wrong (the message names it)
    unavailable, // no simulation is running
    not_found,   // a tick outside the hash history, a missing file
    io,          // a file could not be read or written
};

struct SimApiError {
    SimApiFailure kind = SimApiFailure::invalid;
    std::string   message;
};

using SimApiResult = std::expected<nlohmann::json, SimApiError>;
// Resolves a project-relative path (sim.record / sim.replay files) to an
// absolute one inside the project; the error says why not.
using SimPathResolver = std::function<std::expected<std::filesystem::path, core::Error>(std::string_view)>;

// {} -> {running, tick, tick_hz, speed, paused, units, pending, hash, seed,
// recording, replay}; {running: false} without a simulation.
[[nodiscard]] SimApiResult sim_status(entt::registry& registry, const nlohmann::json& params);
// {ticks = 1} -> {tick, hash}: runs the ticks now.
[[nodiscard]] SimApiResult sim_step(entt::registry& registry, const nlohmann::json& params);
// {factor} -> {speed}
[[nodiscard]] SimApiResult sim_speed(entt::registry& registry, const nlohmann::json& params);
// {paused} -> {paused}
[[nodiscard]] SimApiResult sim_pause(entt::registry& registry, const nlohmann::json& params);
// {tick?} | {range: [a, b]} -> {hashes: [{tick, hash}], oldest_tick, tick}
[[nodiscard]] SimApiResult sim_hash(entt::registry& registry, const nlohmann::json& params);
// {op: "start"} -> {recording, tick}; {op: "stop", path} -> {path, ticks, commands, bytes}
[[nodiscard]] SimApiResult sim_record(entt::registry& registry, const nlohmann::json& params,
                                      const SimPathResolver& resolve);
// {path, until_tick?, verify = true, mode = "run" | "play"} -> a run's
// {ok, tick, end_tick, first_mismatch_tick, expected, actual}, or play's
// {playing, start_tick, end_tick}.
[[nodiscard]] SimApiResult sim_replay(entt::registry& registry, const nlohmann::json& params,
                                      const SimPathResolver& resolve);
// {def, team?, player?, positions | grid, facing_deg?, radius?} -> {tick, sequence, count}
[[nodiscard]] SimApiResult units_spawn(entt::registry& registry, const nlohmann::json& params);
// {team?, player?, def?, ids?, region?, after?, limit?} -> {tick, total, units, next_after?}
[[nodiscard]] SimApiResult units_query(entt::registry& registry, const nlohmann::json& params);

// "0x" and 16 hex digits: hashes are 64-bit, beyond JSON's exact integers.
[[nodiscard]] std::string sim_hash_hex(std::uint64_t hash);

} // namespace engine::scene
