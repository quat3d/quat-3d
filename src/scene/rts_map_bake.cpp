// Gathering the RTS map's integer sources from the scene
// (engine/scene/rts_map_bake.hpp). Runs at bake and stale-check time only;
// the simulation reads the baked file, never this.

#include "engine/scene/rts_map_bake.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/scene/components.hpp"
#include "engine/sim/convert.hpp"
#include "engine/terrain/heightmap.hpp"

namespace engine::scene {

namespace {

constexpr float k_blocker_probe_heights[] = {0.5F, 1.0F, 1.5F};
constexpr float k_navmesh_reach_m = 0.75F;

struct TileRect {
    const terrain::Heightmap* map;
    glm::vec3 centre;
    float x0, z0; // minimum corner
    float size;
};

// A static box that can block: its world transform and extents.
struct Blocker {
    glm::mat4 inverse;
    glm::vec3 centre; // local-space centre (the collider offset)
    glm::vec3 half;
    glm::vec2 min_xz, max_xz; // world AABB on the ground plane
};

std::vector<TileRect> tile_rects(std::span<const NavTerrainTile> terrain) {
    std::vector<TileRect> out;
    for (const NavTerrainTile& t : terrain) {
        if (t.map == nullptr || !t.map->valid()) continue;
        const float size = t.map->tile_size_m;
        out.push_back({t.map, t.centre, t.centre.x - size * 0.5F, t.centre.z - size * 0.5F, size});
    }
    return out;
}

// Ground height (world metres) at (x, z), or nullopt off every tile.
std::optional<float> terrain_height(const std::vector<TileRect>& tiles, float x, float z) {
    for (const TileRect& t : tiles) {
        const float lx = x - t.x0;
        const float lz = z - t.z0;
        if (lx < 0.0F || lz < 0.0F || lx > t.size || lz > t.size) continue;
        return t.centre.y + t.map->sample(lx, lz);
    }
    return std::nullopt;
}

std::vector<Blocker> static_blockers(entt::registry& registry) {
    std::vector<Blocker> out;
    for (auto [e, t, col] : registry.view<const Transform, const Collider>().each()) {
        // The same rule as the navmesh's geometry (collect_nav_geometry).
        if (col.shape != ColliderShape::box || col.is_sensor) continue;
        if (registry.any_of<NavAgent, CharacterController>(e)) continue;
        const auto* body = registry.try_get<RigidBody>(e);
        if (body != nullptr && body->motion != BodyMotion::static_body) continue;
        Blocker b;
        b.inverse = glm::inverse(t.world);
        b.centre = col.offset;
        b.half = col.half_extents;
        b.min_xz = glm::vec2(1.0e30F);
        b.max_xz = glm::vec2(-1.0e30F);
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 sign(((corner & 1) != 0) ? 1.0F : -1.0F, ((corner & 2) != 0) ? 1.0F : -1.0F,
                                 ((corner & 4) != 0) ? 1.0F : -1.0F);
            const glm::vec3 w = glm::vec3(t.world * glm::vec4(col.offset + col.half_extents * sign, 1.0F));
            b.min_xz = glm::min(b.min_xz, glm::vec2(w.x, w.z));
            b.max_xz = glm::max(b.max_xz, glm::vec2(w.x, w.z));
        }
        out.push_back(b);
    }
    return out;
}

bool inside(const Blocker& b, const glm::vec3& world) {
    const glm::vec3 local = glm::vec3(b.inverse * glm::vec4(world, 1.0F)) - b.centre;
    return std::abs(local.x) <= b.half.x && std::abs(local.y) <= b.half.y && std::abs(local.z) <= b.half.z;
}

std::expected<std::int32_t, core::Error> centimetres(float metres) {
    const double cm = std::round(static_cast<double>(metres) * 100.0);
    if (!std::isfinite(cm) || std::abs(cm) > 1.0e9) {
        return std::unexpected(core::Error{"rtsmap: a ground height is not finite or out of range"});
    }
    return static_cast<std::int32_t>(cm);
}

} // namespace

std::expected<sim::RtsMapSource, core::Error> gather_rts_map_source(entt::registry& registry,
                                                                    std::span<const NavTerrainTile> terrain,
                                                                    const RtsMapBakeSettings& settings) {
    for (const NavTerrainTile& t : terrain) {
        // A tile's size comes from a heightmap that may hold anything.
        if (t.map != nullptr && t.map->valid() &&
            !(std::isfinite(t.map->tile_size_m) && t.map->tile_size_m > 0.0F && t.map->tile_size_m <= 1.0e6F)) {
            return std::unexpected(core::Error{"rtsmap: a terrain tile's size is not a finite length in metres"});
        }
    }
    const std::vector<TileRect> tiles = tile_rects(terrain);
    glm::vec2 origin(0.0F);
    std::uint32_t width = settings.width;
    std::uint32_t height = settings.height;
    if (settings.origin) {
        origin = glm::floor(*settings.origin);
    } else if (!tiles.empty()) {
        glm::vec2 lo(1.0e30F), hi(-1.0e30F);
        for (const TileRect& t : tiles) {
            lo = glm::min(lo, glm::vec2(t.x0, t.z0));
            hi = glm::max(hi, glm::vec2(t.x0 + t.size, t.z0 + t.size));
        }
        origin = glm::ceil(lo);
        // Clamped before the cast (a huge tile would make it undefined); the
        // size limit below then reports it.
        const auto cells = [](float metres) {
            return static_cast<std::uint32_t>(std::clamp(std::floor(metres), 0.0F, static_cast<float>(sim::k_rts_max_cells_per_side + 1U)));
        };
        if (width == 0U) width = cells(hi.x - origin.x);
        if (height == 0U) height = cells(hi.y - origin.y);
    } else {
        return std::unexpected(core::Error{"rtsmap: a scene without terrain needs an origin and a size"});
    }
    if (width == 0U || height == 0U) {
        return std::unexpected(core::Error{"rtsmap: the map has no size (give width and height in cells)"});
    }

    sim::RtsMapSource src;
    src.width = width;
    src.height = height;
    const auto fx = sim::fix_from_double(static_cast<double>(origin.x));
    const auto fz = sim::fix_from_double(static_cast<double>(origin.y));
    if (!fx || !fz) return std::unexpected(core::Error{"rtsmap: the origin is outside the simulation's range"});
    src.origin = {*fx, *fz};
    src.params = settings.params;
    src.params.navmesh = settings.navmesh != nullptr && settings.navmesh->valid();
    if (width > sim::k_rts_max_cells_per_side || height > sim::k_rts_max_cells_per_side) {
        return std::unexpected(core::Error{"rtsmap: " + std::to_string(width) + " x " + std::to_string(height) +
                                           " cells is over the limit of " +
                                           std::to_string(sim::k_rts_max_cells_per_side) + " per side"});
    }
    if (!sim::rts_map_fits_world(src.origin, width, height)) {
        return std::unexpected(core::Error{"rtsmap: the map lies outside the simulation's coordinate range"});
    }
    const std::size_t cells = static_cast<std::size_t>(width) * height;
    src.height_cm.assign(cells, 0);
    src.blocked.assign(cells, 0);

    // O(cells x blockers): an offline bake, run once per map in the editor or
    // over MCP, never per frame, so the CPU loop stands (CLAUDE.md "GPU compute
    // first" applies to per-frame work); a coarse blocker grid is the fix if a
    // map ever needs thousands of colliders.
    const std::vector<Blocker> blockers = static_blockers(registry);
    const bool has_navmesh = settings.navmesh != nullptr && settings.navmesh->valid();
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * width + x;
            const float cx = origin.x + static_cast<float>(x) + 0.5F;
            const float cz = origin.y + static_cast<float>(y) + 0.5F;
            float ground = 0.0F;
            if (!tiles.empty()) {
                const auto h = terrain_height(tiles, cx, cz);
                if (!h) {
                    src.blocked[i] = 1; // off the terrain
                    continue;
                }
                ground = *h;
            }
            const auto cm = centimetres(ground);
            if (!cm) return std::unexpected(cm.error());
            src.height_cm[i] = *cm;
            for (const Blocker& b : blockers) {
                if (cx < b.min_xz.x || cx > b.max_xz.x || cz < b.min_xz.y || cz > b.max_xz.y) continue;
                for (const float probe : k_blocker_probe_heights) {
                    if (inside(b, glm::vec3(cx, ground + probe, cz))) {
                        src.blocked[i] = 1;
                        break;
                    }
                }
                if (src.blocked[i] != 0U) break;
            }
            if (src.blocked[i] == 0U && has_navmesh) {
                const auto near = settings.navmesh->nearest_point(glm::vec3(cx, ground, cz));
                if (!near || glm::distance(glm::vec2(near->x, near->z), glm::vec2(cx, cz)) > k_navmesh_reach_m) {
                    src.blocked[i] = 1;
                }
            }
        }
    }
    return src;
}

std::expected<sim::RtsMap, core::Error> bake_scene_rts_map(entt::registry& registry,
                                                           std::span<const NavTerrainTile> terrain,
                                                           const RtsMapBakeSettings& settings) {
    auto src = gather_rts_map_source(registry, terrain, settings);
    if (!src) return std::unexpected(src.error());
    return sim::bake_rts_map(*src);
}

} // namespace engine::scene
