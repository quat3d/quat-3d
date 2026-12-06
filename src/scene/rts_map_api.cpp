// rts.map.bake / rts.map.status (engine/scene/rts_map_api.hpp).

#include "engine/scene/rts_map_api.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "engine/core/confined_file.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/rts_map_bake.hpp"
#include "engine/scene/rts_map_gather.hpp"
#include "engine/scene/rts_map_job.hpp"
#include "scene/rts_map_api_internal.hpp"
#include "engine/core/xxhash64.hpp"
#include "engine/sim/bytes.hpp"
#include "engine/sim/convert.hpp"
#include "engine/sim/rts_map.hpp"
#include "scene/sim_api_internal.hpp"

namespace engine::scene {

using nlohmann::json;
using namespace sim_api_detail;

namespace rts_api {

namespace {
constexpr double k_max_origin_m = 16384.0; // the simulation's coordinate range
constexpr std::string_view k_extension = ".rtsmap";
} // namespace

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

RtsMapBakeSettings settings_of(const sim::RtsMap& map) {
    RtsMapBakeSettings settings;
    settings.origin = glm::vec2(sim::to_float(map.origin.x), sim::to_float(map.origin.y));
    settings.width = map.width;
    settings.height = map.height;
    settings.params.class_radius_cm = map.class_radius_cm;
    settings.params.max_slope_cm_per_m = map.max_slope_cm_per_m;
    return settings;
}

std::uint64_t settings_key(const RtsMapBakeSettings& s, bool uses_navmesh) {
    sim::ByteWriter w;
    w.u8(s.origin.has_value() ? 1U : 0U);
    if (s.origin) {
        w.u32(static_cast<std::uint32_t>(static_cast<std::int32_t>(s.origin->x)));
        w.u32(static_cast<std::uint32_t>(static_cast<std::int32_t>(s.origin->y)));
    }
    w.u32(s.width);
    w.u32(s.height);
    for (const std::uint16_t r : s.params.class_radius_cm) w.u16(r);
    w.u32(s.params.max_slope_cm_per_m);
    w.u8(uses_navmesh ? 1U : 0U);
    return core::xxhash64(w.bytes());
}

std::expected<BakeRequest, SimApiError> parse_bake_request(const json& params,
                                                           const std::filesystem::path& project_root,
                                                           std::string_view method) {
    const std::string m(method);
    core::JsonFields f(params, m);
    BakeRequest req;
    std::vector<double> origin;
    std::vector<double> size;
    std::vector<double> radii;
    std::uint32_t slope = 0;
    const bool has_slope = f.has("max_slope_cm_per_m");
    f.string("path", req.path, 1024)
        .number_list("origin", origin, 2)
        .number_list("size", size, 2)
        .number_list("radii_cm", radii, sim::k_rts_size_classes)
        .boolean("navmesh", req.use_navmesh)
        .boolean("async", req.async)
        .integer("max_slope_cm_per_m", slope, 1, 100000);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (auto ok = check_map_path(project_root, m + ".path", req.path); !ok) return std::unexpected(ok.error());

    RtsMapBakeSettings& settings = req.settings;
    if (!origin.empty()) {
        if (origin.size() != 2U) return invalid(m + ".origin: expected [x, z] in metres");
        for (const double v : origin) {
            if (!std::isfinite(v) || std::abs(v) > k_max_origin_m) {
                return invalid(m + ".origin: expected finite metres within +-16384");
            }
        }
        settings.origin = glm::vec2(static_cast<float>(origin[0]), static_cast<float>(origin[1]));
    }
    if (!size.empty()) {
        if (size.size() != 2U) return invalid(m + ".size: expected [width, height] in cells");
        for (const double v : size) {
            if (!(v >= 1.0) || v > static_cast<double>(sim::k_rts_max_cells_per_side) || v != static_cast<double>(static_cast<std::uint32_t>(v))) {
                return invalid(m + ".size: each side is a whole number of cells in 1.." +
                               std::to_string(sim::k_rts_max_cells_per_side));
            }
        }
        settings.width = static_cast<std::uint32_t>(size[0]);
        settings.height = static_cast<std::uint32_t>(size[1]);
    }
    if (!radii.empty()) {
        if (radii.size() != sim::k_rts_size_classes) return invalid(m + ".radii_cm: expected 4 radii in centimetres");
        for (std::size_t c = 0; c < radii.size(); ++c) {
            if (!(radii[c] >= 0.0) || radii[c] > 65535.0 || radii[c] != static_cast<double>(static_cast<std::uint16_t>(radii[c]))) {
                return invalid(m + ".radii_cm: each radius is a whole number of centimetres in 0..65535");
            }
            settings.params.class_radius_cm[c] = static_cast<std::uint16_t>(radii[c]);
        }
    }
    if (has_slope) settings.params.max_slope_cm_per_m = slope;
    return req;
}

} // namespace rts_api

namespace {
using namespace rts_api;
} // namespace

SimApiResult rts_map_bake(entt::registry& registry, const json& params, const std::filesystem::path& project_root,
                          const RtsMapTerrainProvider& terrain) {
    auto req = parse_bake_request(params, project_root, "rts.map.bake");
    if (!req) return std::unexpected(req.error());
    if (!terrain) return fail(SimApiFailure::unavailable, "rts.map.bake: no terrain source in this build");
    if (req->async) return rts_map_start_job(registry, RtsMapJobKind::bake, *req, project_root, terrain);
    const RtsMapTerrain world = terrain();
    RtsMapBakeSettings settings = req->settings;
    if (req->use_navmesh) {
        if (world.navmesh == nullptr || !world.navmesh->valid()) {
            return invalid("rts.map.bake.navmesh: no navmesh is baked (run nav.bake first)");
        }
        settings.navmesh = world.navmesh;
    }
    const std::uint64_t stamp = rts_map_scene_stamp(registry, {world.tiles, world.navmesh});
    auto source = gather_rts_map_source(registry, world.tiles, settings);
    if (!source) return invalid("rts.map.bake: " + source.error().message);
    auto map = sim::bake_rts_map(*source);
    if (!map) return invalid("rts.map.bake: " + map.error().message);
    const std::vector<std::byte> bytes = sim::write_rts_map(*map);
    if (auto ok = core::write_confined(project_root, req->path, bytes); !ok) {
        return std::unexpected(confined_failure(ok.error(), "rts.map.bake.path", req->path));
    }
    rts_map_jobs(registry).remember(settings_key(settings_of(*map), req->use_navmesh), stamp, map->source_hash);
    return describe(*map, req->path, bytes.size());
}

SimApiResult rts_map_status(entt::registry& registry, const json& params, const std::filesystem::path& project_root,
                            const RtsMapTerrainProvider& terrain) {
    core::JsonFields f(params, "rts.map.status");
    std::string path;
    bool async = false;
    f.string("path", path, 1024).boolean("async", async);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (auto ok = check_map_path(project_root, "rts.map.status.path", path); !ok) return std::unexpected(ok.error());
    if (!terrain) return fail(SimApiFailure::unavailable, "rts.map.status: no terrain source in this build");
    if (async) {
        BakeRequest req;
        req.path = path;
        return rts_map_start_job(registry, RtsMapJobKind::check, req, project_root, terrain);
    }
    auto bytes = core::read_confined(project_root, path, k_max_file_bytes);
    if (!bytes) return std::unexpected(confined_failure(bytes.error(), "rts.map.status.path", path));
    auto map = sim::parse_rts_map(*bytes);
    if (!map) return invalid("rts.map.status.path: " + map.error().message);
    json out = describe(*map, path, bytes->size());
    return rts_map_check_report(registry, *map, std::move(out), terrain());
}

} // namespace engine::scene
