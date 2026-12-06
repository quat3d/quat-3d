#pragma once

// Helpers shared by the RTS map API's files (rts_map_api.cpp, rts_map_job.cpp).

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "engine/core/confined_file.hpp"
#include "engine/scene/rts_map_bake.hpp"
#include "engine/scene/rts_map_job.hpp"
#include "engine/scene/sim_api.hpp"
#include "engine/sim/rts_map.hpp"

namespace engine::scene::rts_api {

inline constexpr std::uint64_t k_max_file_bytes = std::uint64_t{256} << 20;

// A validated rts.map.bake request.
struct BakeRequest {
    std::string path;
    RtsMapBakeSettings settings;
    bool use_navmesh = false;
    bool async = false;
};

// Reads the bake parameters (path, origin, size, navmesh, radii_cm,
// max_slope_cm_per_m, async) from `params`, naming `method` in errors.
[[nodiscard]] std::expected<BakeRequest, SimApiError> parse_bake_request(const nlohmann::json& params,
                                                                         const std::filesystem::path& project_root,
                                                                         std::string_view method);

// The request's path: non-empty, ending in .rtsmap, with a project root to
// resolve it in.
[[nodiscard]] std::expected<void, SimApiError> check_map_path(const std::filesystem::path& project_root,
                                                              std::string_view field, const std::string& path);
[[nodiscard]] SimApiError confined_failure(const core::ConfinedError& e, std::string_view field,
                                           const std::string& path);
// {path, width, height, origin, sectors, portals, links, bytes, hash,
// source_hash, navmesh}
[[nodiscard]] nlohmann::json describe(const sim::RtsMap& map, const std::string& path, std::size_t bytes);
// The settings a map was baked with (what a stale check re-gathers with).
[[nodiscard]] RtsMapBakeSettings settings_of(const sim::RtsMap& map);
// A hash of the gather's settings: the key of the stale-check cache.
[[nodiscard]] std::uint64_t settings_key(const RtsMapBakeSettings& settings, bool uses_navmesh);

} // namespace engine::scene::rts_api

namespace engine::scene {

// Starts an async job for the request and returns {job, kind, state}.
[[nodiscard]] SimApiResult rts_map_start_job(entt::registry& registry, RtsMapJobKind kind,
                                             const rts_api::BakeRequest& request,
                                             const std::filesystem::path& project_root,
                                             const RtsMapTerrainProvider& provider);
// rts.map.status's answer for a parsed map: `out` (the map's description)
// plus {stale, stale_reason?}, re-gathering the scene unless the stamp matches
// a remembered gather.
[[nodiscard]] SimApiResult rts_map_check_report(entt::registry& registry, const sim::RtsMap& map,
                                                nlohmann::json out, const RtsMapTerrain& world);

} // namespace engine::scene
