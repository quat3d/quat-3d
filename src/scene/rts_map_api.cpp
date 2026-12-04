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
                          const RtsMapTerrainProvider& terrain) {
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

    if (!terrain) return fail(SimApiFailure::unavailable, "rts.map.bake: no terrain source in this build");
    const RtsMapTerrain world = terrain();
    if (use_navmesh) {
        if (world.navmesh == nullptr || !world.navmesh->valid()) {
            return invalid("rts.map.bake.navmesh: no navmesh is baked (run nav.bake first)");
        }
        settings.navmesh = world.navmesh;
    }
    auto map = bake_scene_rts_map(registry, world.tiles, settings);
    if (!map) return invalid("rts.map.bake: " + map.error().message);
    const std::vector<std::byte> bytes = sim::write_rts_map(*map);
    if (auto ok = core::write_confined(project_root, path, bytes); !ok) {
        return std::unexpected(confined_failure(ok.error(), "rts.map.bake.path", path));
    }
    return describe(*map, path, bytes.size());
}

SimApiResult rts_map_status(entt::registry& registry, const json& params, const std::filesystem::path& project_root,
                            const RtsMapTerrainProvider& terrain) {
    core::JsonFields f(params, "rts.map.status");
    std::string path;
    f.string("path", path, 1024);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!terrain) return fail(SimApiFailure::unavailable, "rts.map.status: no terrain source in this build");
    if (auto ok = check_map_path(project_root, "rts.map.status.path", path); !ok) return std::unexpected(ok.error());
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
    auto source = gather_rts_map_source(registry, world.tiles, settings);
    if (!source) {
        out["stale"] = true;
        out["stale_reason"] = source.error().message;
        return out;
    }
    const bool stale = sim::rts_map_is_stale(*map, *source);
    out["stale"] = stale;
    if (stale) out["stale_reason"] = "the terrain, colliders or navmesh changed since the bake (rts.map.bake again)";
    return out;
}

} // namespace engine::scene
