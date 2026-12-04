// Gathering the RTS map's integer sources from the scene
// (engine/scene/rts_map_bake.hpp). Runs at bake and stale-check time only;
// the simulation reads the baked file, never this.

#include "engine/scene/rts_map_bake.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/core/xxhash64.hpp"
#include "engine/scene/components.hpp"
#include "engine/sim/convert.hpp"
#include "engine/terrain/heightmap.hpp"

namespace engine::scene {

namespace {

constexpr float k_blocker_probe_heights[] = {0.5F, 1.0F, 1.5F};
constexpr float k_navmesh_reach_m = 0.75F;

// A tile as the bake reads it: a copy, so a worker never touches the scene's
// heightmaps (resolution, tile size and heights only).
struct TileCopy {
    terrain::Heightmap map;
    glm::vec3 centre{0.0F};
};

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


std::vector<TileRect> tile_rects(const std::vector<TileCopy>& tiles) {
    std::vector<TileRect> out;
    for (const TileCopy& t : tiles) {
        const float size = t.map.tile_size_m;
        out.push_back({&t.map, t.centre, t.centre.x - size * 0.5F, t.centre.z - size * 0.5F, size});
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

// Folds the bytes of `value` into the running hash.
template <typename T>
void mix(std::uint64_t& h, const T& value) {
    h = core::xxhash64(std::as_bytes(std::span<const T, 1>(&value, 1)), h);
}

// A uniform grid over the map, one bucket per sector, listing the blockers
// whose footprint can reach a cell of it (conservatively: the exact box test
// still decides), in blocker order. Replaces the all-blockers loop per cell.
struct BlockerGrid {
    std::uint32_t nx = 0;
    std::uint32_t ny = 0;
    std::vector<std::vector<std::uint32_t>> buckets;

    BlockerGrid(const std::vector<Blocker>& blockers, glm::vec2 origin, std::uint32_t width, std::uint32_t height)
        : nx((width + sim::k_rts_sector_cells - 1U) / sim::k_rts_sector_cells),
          ny((height + sim::k_rts_sector_cells - 1U) / sim::k_rts_sector_cells),
          buckets(static_cast<std::size_t>(nx) * ny) {
        const auto range = [](float lo_m, float hi_m, float o, std::uint32_t cells, std::int64_t& lo, std::int64_t& hi) {
            // Cell centres lie at o + i + 0.5; a metre of slack each side.
            lo = static_cast<std::int64_t>(std::floor(static_cast<double>(lo_m) - static_cast<double>(o))) - 1;
            hi = static_cast<std::int64_t>(std::ceil(static_cast<double>(hi_m) - static_cast<double>(o))) + 1;
            if (hi < 0 || lo > static_cast<std::int64_t>(cells) - 1) return false;
            lo = std::max<std::int64_t>(lo, 0);
            hi = std::min<std::int64_t>(hi, static_cast<std::int64_t>(cells) - 1);
            return true;
        };
        for (std::uint32_t i = 0; i < blockers.size(); ++i) {
            const Blocker& b = blockers[i];
            if (!std::isfinite(b.min_xz.x) || !std::isfinite(b.min_xz.y) || !std::isfinite(b.max_xz.x) ||
                !std::isfinite(b.max_xz.y)) {
                continue; // no cell centre compares inside a non-finite box
            }
            std::int64_t x0 = 0, x1 = 0, y0 = 0, y1 = 0;
            if (!range(b.min_xz.x, b.max_xz.x, origin.x, width, x0, x1) ||
                !range(b.min_xz.y, b.max_xz.y, origin.y, height, y0, y1)) {
                continue;
            }
            const auto cell = static_cast<std::int64_t>(sim::k_rts_sector_cells);
            for (std::int64_t by = y0 / cell; by <= y1 / cell; ++by) {
                for (std::int64_t bx = x0 / cell; bx <= x1 / cell; ++bx) {
                    buckets[static_cast<std::size_t>(by) * nx + static_cast<std::size_t>(bx)].push_back(i);
                }
            }
        }
    }

    [[nodiscard]] const std::vector<std::uint32_t>& at(std::uint32_t x, std::uint32_t y) const {
        return buckets[static_cast<std::size_t>(y / sim::k_rts_sector_cells) * nx + x / sim::k_rts_sector_cells];
    }
};

} // namespace

// What a bake reads, copied: nothing in it points into the scene.
struct RtsMapWorld {
    std::vector<TileCopy> tiles;
    std::vector<Blocker> blockers;
    nav::NavMeshSnapshot navmesh;
    std::uint64_t revision = 0;
};

namespace {
std::uint64_t world_revision(const std::vector<Blocker>& blockers, std::span<const NavTerrainTile> terrain,
                             const nav::NavMesh* navmesh) {
    std::uint64_t h = 0x7274736d6170ULL; // "rtsmap"
    for (const Blocker& b : blockers) {
        mix(h, b.inverse);
        mix(h, b.centre);
        mix(h, b.half);
    }
    mix(h, static_cast<std::uint64_t>(blockers.size()));
    for (const NavTerrainTile& t : terrain) {
        if (t.map == nullptr || !t.map->valid()) continue;
        mix(h, t.centre);
        mix(h, t.map->resolution);
        mix(h, t.map->tile_size_m);
        h = core::xxhash64(std::as_bytes(std::span<const float>(t.map->heights)), h);
    }
    mix(h, navmesh != nullptr && navmesh->valid() ? navmesh->generation() : std::uint64_t{0});
    return h;
}
} // namespace

std::uint64_t rts_map_world_revision(entt::registry& registry, std::span<const NavTerrainTile> terrain,
                                     const nav::NavMesh* navmesh) {
    return world_revision(static_blockers(registry), terrain, navmesh);
}

std::shared_ptr<RtsMapWorld> snapshot_rts_map_world(entt::registry& registry, std::span<const NavTerrainTile> terrain,
                                                    const nav::NavMesh* navmesh) {
    auto world = std::make_shared<RtsMapWorld>();
    world->blockers = static_blockers(registry);
    for (const NavTerrainTile& t : terrain) {
        if (t.map == nullptr || !t.map->valid()) {
            continue;
        }
        TileCopy copy;
        copy.map.resolution = t.map->resolution;
        copy.map.tile_size_m = t.map->tile_size_m;
        copy.map.heights = t.map->heights;
        copy.centre = t.centre;
        world->tiles.push_back(std::move(copy));
    }
    if (navmesh != nullptr && navmesh->valid()) world->navmesh = navmesh->snapshot();
    world->revision = world_revision(world->blockers, terrain, navmesh);
    return world;
}

std::uint64_t rts_map_world_revision(const RtsMapWorld& world) { return world.revision; }

std::expected<sim::RtsMapSource, core::Error> gather_rts_map_source(const RtsMapWorld& world,
                                                                    const RtsMapBakeSettings& settings,
                                                                    sim::RtsMapBakeProgress* progress) {
    for (const TileCopy& t : world.tiles) {
        // A tile's size comes from a heightmap that may hold anything.
        if (!(std::isfinite(t.map.tile_size_m) && t.map.tile_size_m > 0.0F && t.map.tile_size_m <= 1.0e6F)) {
            return std::unexpected(core::Error{"rtsmap: a terrain tile's size is not a finite length in metres"});
        }
    }
    const std::vector<TileRect> tiles = tile_rects(world.tiles);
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
    src.params.navmesh = world.navmesh.valid();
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

    // The blockers a cell can meet come from a grid with a bucket per sector,
    // so the loop is O(cells x blockers per sector), not O(cells x blockers).
    const BlockerGrid grid(world.blockers, origin, width, height);
    const bool has_navmesh = world.navmesh.valid();
    const std::uint32_t sector_rows = (height + sim::k_rts_sector_cells - 1U) / sim::k_rts_sector_cells;
    if (progress != nullptr) progress->begin(sim::RtsMapBakeProgress::Phase::gather, sector_rows);
    for (std::uint32_t y = 0; y < height; ++y) {
        if (progress != nullptr && progress->cancelled()) return std::unexpected(core::Error{sim::k_rts_bake_cancelled});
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
            for (const std::uint32_t bi : grid.at(x, y)) {
                const Blocker& b = world.blockers[bi];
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
                const auto near = world.navmesh.nearest_point(glm::vec3(cx, ground, cz));
                if (!near || glm::distance(glm::vec2(near->x, near->z), glm::vec2(cx, cz)) > k_navmesh_reach_m) {
                    src.blocked[i] = 1;
                }
            }
        }
        if (progress != nullptr && ((y + 1U) % sim::k_rts_sector_cells == 0U || y + 1U == height)) {
            progress->rows_done.store((y + sim::k_rts_sector_cells) / sim::k_rts_sector_cells, std::memory_order_relaxed);
        }
    }
    return src;
}

std::expected<sim::RtsMapSource, core::Error> gather_rts_map_source(entt::registry& registry,
                                                                    std::span<const NavTerrainTile> terrain,
                                                                    const RtsMapBakeSettings& settings) {
    return gather_rts_map_source(*snapshot_rts_map_world(registry, terrain, settings.navmesh), settings);
}

std::expected<sim::RtsMap, core::Error> bake_scene_rts_map(entt::registry& registry,
                                                           std::span<const NavTerrainTile> terrain,
                                                           const RtsMapBakeSettings& settings) {
    auto src = gather_rts_map_source(registry, terrain, settings);
    if (!src) return std::unexpected(src.error());
    return sim::bake_rts_map(*src);
}

} // namespace engine::scene
