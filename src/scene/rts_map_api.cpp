// rts.map.bake / rts.map.status (engine/scene/rts_map_api.hpp).

#include "engine/scene/rts_map_api.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "engine/core/confined_file.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/rts_map_bake.hpp"
#include "engine/scene/rts_map_jobs.hpp"
#include "engine/sim/convert.hpp"
#include "engine/sim/rts_map.hpp"
#include "scene/sim_api_internal.hpp"

namespace engine::scene {

using nlohmann::json;
using namespace sim_api_detail;

namespace {

constexpr std::uint64_t k_max_file_bytes = std::uint64_t{256} << 20;
constexpr double k_max_origin_m = 16384.0; // the simulation's coordinate range
constexpr std::string_view k_extension = ".rtsmap";

// The request's path: non-empty, ending in .rtsmap. Where it lands is decided
// by core::read_confined / write_confined, which walk it from the project root
// without following a link out of it (#385).
std::expected<void, SimApiError> check_map_path(const std::filesystem::path& project_root, std::string_view field,
                                                const std::string& path) {
    if (path.empty()) return invalid(std::string(field) + ": required (a project-relative path ending in .rtsmap)");
    if (path.size() < k_extension.size() || path.compare(path.size() - k_extension.size(), k_extension.size(), k_extension) != 0) {
        return invalid(std::string(field) + ": expected a path ending in .rtsmap");
    }
    if (project_root.empty()) return fail(SimApiFailure::unavailable, std::string(field) + ": no project root to resolve paths in");
    return {};
}

SimApiError confined_failure(const core::ConfinedError& e, std::string_view field, const std::string& path) {
    using Kind = core::ConfinedError::Kind;
    const std::string what = std::string(field) + ": '" + path + "': " + e.message;
    switch (e.kind) {
    case Kind::not_found: return {SimApiFailure::not_found, what + " (bake it first with rts.map.bake)"};
    case Kind::io: return {SimApiFailure::io, what};
    default: return {SimApiFailure::invalid, what}; // escapes the project, not a file, too large, malformed
    }
}

json describe(const sim::RtsMap& map, const std::string& path, std::size_t bytes) {
    return json{{"path", path},
                {"width", map.width},
                {"height", map.height},
                {"origin", json::array({sim::to_double(map.origin.x), sim::to_double(map.origin.y)})},
                {"sectors", json::array({map.sectors_x(), map.sectors_y()})},
                {"portals", map.portals.size()},
                {"links", map.links.size()},
                {"bytes", bytes},
                {"hash", sim_hash_hex(sim::rts_map_hash(map))},
                {"source_hash", sim_hash_hex(map.source_hash)},
                {"navmesh", (map.flags & sim::k_rts_map_uses_navmesh) != 0U}};
}

} // namespace

SimApiResult rts_map_bake(entt::registry& registry, const json& params, const std::filesystem::path& project_root,
                          const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs) {
    core::JsonFields f(params, "rts.map.bake");
    std::string path;
    std::vector<double> origin;
    std::vector<double> size;
    std::vector<double> radii;
    bool use_navmesh = false;
    std::uint32_t slope = 0;
    const bool has_slope = f.has("max_slope_cm_per_m");
    f.string("path", path, 1024)
        .number_list("origin", origin, 2)
        .number_list("size", size, 2)
        .number_list("radii_cm", radii, sim::k_rts_size_classes)
        .boolean("navmesh", use_navmesh)
        .integer("max_slope_cm_per_m", slope, 1, 100000);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (auto ok = check_map_path(project_root, "rts.map.bake.path", path); !ok) return std::unexpected(ok.error());
    // A path that leaves the project is refused now, not minutes later in the
    // job. Only the folder is checked: a link as the file itself is replaced
    // by the write, never followed, and the write is core::write_confined's,
    // which does not trust this check (#385).
    if (const std::string folder = std::filesystem::path(path).parent_path().generic_string(); !folder.empty()) {
        if (auto in_root = core::confine_to_root(project_root, folder); !in_root) {
            return invalid("rts.map.bake.path: '" + path + "': " + in_root.error().message);
        }
    }

    RtsMapBakeSettings settings;
    if (!origin.empty()) {
        if (origin.size() != 2U) return invalid("rts.map.bake.origin: expected [x, z] in metres");
        for (const double v : origin) {
            if (!std::isfinite(v) || std::abs(v) > k_max_origin_m) {
                return invalid("rts.map.bake.origin: expected finite metres within +-16384");
            }
        }
        settings.origin = glm::vec2(static_cast<float>(origin[0]), static_cast<float>(origin[1]));
    }
    if (!size.empty()) {
        if (size.size() != 2U) return invalid("rts.map.bake.size: expected [width, height] in cells");
        for (const double v : size) {
            if (!(v >= 1.0) || v > static_cast<double>(sim::k_rts_max_cells_per_side) || v != static_cast<double>(static_cast<std::uint32_t>(v))) {
                return invalid("rts.map.bake.size: each side is a whole number of cells in 1.." +
                               std::to_string(sim::k_rts_max_cells_per_side));
            }
        }
        settings.width = static_cast<std::uint32_t>(size[0]);
        settings.height = static_cast<std::uint32_t>(size[1]);
    }
    if (!radii.empty()) {
        if (radii.size() != sim::k_rts_size_classes) return invalid("rts.map.bake.radii_cm: expected 4 radii in centimetres");
        for (std::size_t c = 0; c < radii.size(); ++c) {
            if (!(radii[c] >= 0.0) || radii[c] > 65535.0 || radii[c] != static_cast<double>(static_cast<std::uint16_t>(radii[c]))) {
                return invalid("rts.map.bake.radii_cm: each radius is a whole number of centimetres in 0..65535");
            }
            settings.params.class_radius_cm[c] = static_cast<std::uint16_t>(radii[c]);
        }
    }
    if (has_slope) settings.params.max_slope_cm_per_m = slope;

    if (!terrain || jobs == nullptr) return fail(SimApiFailure::unavailable, "rts.map.bake: no terrain source in this build");
    const RtsMapTerrain world = terrain();
    if (use_navmesh) {
        if (world.navmesh == nullptr || !world.navmesh->valid()) {
            return invalid("rts.map.bake.navmesh: no navmesh is baked (run nav.bake first)");
        }
        settings.navmesh = world.navmesh;
    }
    // Everything the worker reads is copied here, on the main thread; the
    // scene may change while it runs (the job then reports scene_changed).
    const std::shared_ptr<RtsMapWorld> snapshot = snapshot_rts_map_world(registry, world.tiles, settings.navmesh);
    const std::uint64_t revision = rts_map_world_revision(*snapshot);
    settings.navmesh = nullptr; // the snapshot carries the navmesh
    RtsMapJobWork work = [snapshot, settings, root = project_root, path, revision](sim::RtsMapBakeProgress& progress)
        -> std::expected<RtsMapJobOutput, core::Error> {
        auto source = gather_rts_map_source(*snapshot, settings, &progress);
        if (!source) return std::unexpected(source.error());
        auto map = sim::bake_rts_map(*source, &progress);
        if (!map) return std::unexpected(map.error());
        if (progress.cancelled()) return std::unexpected(core::Error{sim::k_rts_bake_cancelled});
        const std::vector<std::byte> bytes = sim::write_rts_map(*map);
        if (auto ok = core::write_confined(root, path, bytes); !ok) {
            return std::unexpected(core::Error{confined_failure(ok.error(), "rts.map.bake.path", path).message});
        }
        RtsMapJobOutput out;
        out.report = describe(*map, path, bytes.size());
        out.cache_key = RtsMapJobs::cache_key(revision, source->width, source->height, source->origin, source->params);
        out.source_hash = map->source_hash;
        return out;
    };
    const std::uint32_t id = jobs->start(std::move(work), path, revision, use_navmesh);
    return json{{"job", id}, {"state", "running"}, {"path", path}, {"revision", sim_hash_hex(revision)}};
}

namespace {

// The job named by `params.job`.
std::expected<RtsMapJobInfo, SimApiError> find_job(const json& params, RtsMapJobs* jobs, const char* method) {
    core::JsonFields f(params, method);
    std::uint32_t id = 0;
    f.integer("job", id, 1, 0x7fffffff);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!f.has("job")) return invalid(std::string(method) + ".job: required (the id rts.map.bake returned)");
    if (jobs == nullptr) return fail(SimApiFailure::unavailable, std::string(method) + ": no job service in this build");
    auto info = jobs->info(id);
    if (!info) {
        return fail(SimApiFailure::not_found, std::string(method) + ".job: no job " + std::to_string(id) +
                                                  " (unknown, or dropped: the last 16 finished jobs are kept)");
    }
    return *info;
}

json describe_job(entt::registry& registry, const RtsMapJobInfo& info, const RtsMapTerrainProvider& terrain) {
    json out{{"job", info.id},
             {"state", rts_map_job_state_name(info.state)},
             {"path", info.path},
             {"phase", info.phase == sim::RtsMapBakeProgress::Phase::gather ? "gather" : "bake"},
             {"rows_done", info.rows_done},
             {"rows_total", info.rows_total},
             {"cancel_requested", info.cancel_requested},
             {"revision", sim_hash_hex(info.revision)}};
    if (info.state == RtsMapJobState::done) {
        out["result"] = info.report;
        if (terrain) {
            const RtsMapTerrain world = terrain();
            const nav::NavMesh* navmesh = info.uses_navmesh ? world.navmesh : nullptr;
            out["scene_changed"] = rts_map_world_revision(registry, world.tiles, navmesh) != info.revision;
        }
    } else if (info.state == RtsMapJobState::failed) {
        out["error"] = info.error;
    }
    return out;
}

} // namespace

SimApiResult rts_map_job(entt::registry& registry, const json& params, const std::filesystem::path&,
                         const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs) {
    auto info = find_job(params, jobs, "rts.map.job");
    if (!info) return std::unexpected(info.error());
    return describe_job(registry, *info, terrain);
}

SimApiResult rts_map_cancel(entt::registry& registry, const json& params, const std::filesystem::path&,
                            const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs) {
    auto info = find_job(params, jobs, "rts.map.cancel");
    if (!info) return std::unexpected(info.error());
    (void)jobs->cancel(info->id);
    return describe_job(registry, *jobs->info(info->id), terrain);
}

SimApiResult rts_map_status(entt::registry& registry, const json& params, const std::filesystem::path& project_root,
                            const RtsMapTerrainProvider& terrain, RtsMapJobs* jobs) {
    core::JsonFields f(params, "rts.map.status");
    std::string path;
    f.string("path", path, 1024);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (auto ok = check_map_path(project_root, "rts.map.status.path", path); !ok) return std::unexpected(ok.error());
    if (!terrain) return fail(SimApiFailure::unavailable, "rts.map.status: no terrain source in this build");
    auto bytes = core::read_confined(project_root, path, k_max_file_bytes);
    if (!bytes) return std::unexpected(confined_failure(bytes.error(), "rts.map.status.path", path));
    auto map = sim::parse_rts_map(*bytes);
    if (!map) return invalid("rts.map.status.path: " + map.error().message);
    json out = describe(*map, path, bytes->size());

    const RtsMapTerrain world = terrain();
    RtsMapBakeSettings settings;
    settings.origin = glm::vec2(sim::to_float(map->origin.x), sim::to_float(map->origin.y));
    settings.width = map->width;
    settings.height = map->height;
    settings.params.class_radius_cm = map->class_radius_cm;
    settings.params.max_slope_cm_per_m = map->max_slope_cm_per_m;
    const bool needs_navmesh = (map->flags & sim::k_rts_map_uses_navmesh) != 0U;
    if (needs_navmesh) {
        if (world.navmesh == nullptr || !world.navmesh->valid()) {
            out["stale"] = true;
            out["stale_reason"] = "the map agrees with the navmesh and no navmesh is baked (run nav.bake)";
            return out;
        }
        settings.navmesh = world.navmesh;
    }
    // The gather is cached per scene revision: polling status over an
    // unchanged scene costs a hash of the inputs, not a re-gather (#611).
    const std::uint64_t revision = rts_map_world_revision(registry, world.tiles, settings.navmesh);
    const std::uint64_t key = RtsMapJobs::cache_key(revision, map->width, map->height, map->origin, [&] {
        sim::RtsMapBakeParams p = settings.params;
        p.navmesh = needs_navmesh;
        return p;
    }());
    std::optional<std::uint64_t> source_hash = jobs != nullptr ? jobs->cached_source_hash(key) : std::nullopt;
    if (!source_hash) {
        auto source = gather_rts_map_source(registry, world.tiles, settings);
        if (!source) {
            out["stale"] = true;
            out["stale_reason"] = source.error().message;
            return out;
        }
        source_hash = sim::rts_map_source_hash(*source);
        if (jobs != nullptr) jobs->cache_source_hash(key, *source_hash);
    }
    const bool stale = map->source_hash != *source_hash;
    out["stale"] = stale;
    if (stale) out["stale_reason"] = "the terrain, colliders or navmesh changed since the bake (rts.map.bake again)";
    return out;
}

} // namespace engine::scene
