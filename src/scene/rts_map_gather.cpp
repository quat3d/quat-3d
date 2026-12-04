// Gathering the RTS map's integer sources from the scene, in steps
// (engine/scene/rts_map_gather.hpp). Runs at bake and stale-check time only;
// the simulation reads the baked file, never this.

#include "engine/scene/rts_map_gather.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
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

struct TileRect {
    const terrain::Heightmap* map;
    glm::vec3 centre;
    float x0, z0; // minimum corner
    float size;
};


template <typename T>
void put(std::vector<std::byte>& bytes, const T& v) {
    const auto* p = reinterpret_cast<const std::byte*>(&v);
    bytes.insert(bytes.end(), p, p + sizeof(T));
}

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

std::vector<RtsMapBlocker> static_blockers(entt::registry& registry) {
    std::vector<RtsMapBlocker> out;
    for (auto [e, t, col] : registry.view<const Transform, const Collider>().each()) {
        // The same rule as the navmesh's geometry (collect_nav_geometry).
        if (col.shape != ColliderShape::box || col.is_sensor) continue;
        if (registry.any_of<NavAgent, CharacterController>(e)) continue;
        const auto* body = registry.try_get<RigidBody>(e);
        if (body != nullptr && body->motion != BodyMotion::static_body) continue;
        RtsMapBlocker b;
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

bool inside(const RtsMapBlocker& b, const glm::vec3& world) {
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

std::uint64_t rts_map_scene_stamp(entt::registry& registry, const RtsMapGatherView& view) {
    // Everything a gather reads, as the engine has it right now: the tiles
    // (where they are, how big, their edit revision), the static boxes and
    // the navmesh bake. Two equal stamps mean a gather started under one is
    // still valid under the other; comparing is O(tiles + colliders).
    std::vector<std::byte> bytes;
    for (const NavTerrainTile& t : view.tiles) {
        if (t.map == nullptr || !t.map->valid()) continue;
        put(bytes, t.centre);
        put(bytes, t.map->tile_size_m);
        put(bytes, t.map->resolution);
        put(bytes, t.map->edit_revision);
        put(bytes, t.map->gpu_tile);
        put(bytes, t.map->heights.size());
        put(bytes, t.map->min_height);
        put(bytes, t.map->max_height);
        // A strided sample of the heights, so a regenerated tile of the same
        // size reads as changed (edits bump edit_revision; this catches the
        // rest without hashing megabytes every frame).
        const std::size_t n = t.map->heights.size();
        const std::size_t stride = std::max<std::size_t>(1, n / 509U);
        for (std::size_t i = 0; i < n; i += stride) put(bytes, t.map->heights[i]);
    }
    put(bytes, std::uint8_t{0xFF});
    for (const RtsMapBlocker& b : static_blockers(registry)) {
        put(bytes, b.inverse);
        put(bytes, b.centre);
        put(bytes, b.half);
    }
    put(bytes, std::uint8_t{0xFE});
    put(bytes, view.navmesh != nullptr && view.navmesh->valid() ? view.navmesh->generation() : std::uint64_t{0});
    return core::xxhash64(bytes);
}

RtsMapGatherer::RtsMapGatherer(const RtsMapBakeSettings& settings) : settings_(settings) {}

std::expected<void, core::Error> RtsMapGatherer::begin(entt::registry& registry, const RtsMapGatherView& view) {
    row_ = 0;
    for (const NavTerrainTile& t : view.tiles) {
        // A tile's size comes from a heightmap that may hold anything.
        if (t.map != nullptr && t.map->valid() &&
            !(std::isfinite(t.map->tile_size_m) && t.map->tile_size_m > 0.0F && t.map->tile_size_m <= 1.0e6F)) {
            return std::unexpected(core::Error{"rtsmap: a terrain tile's size is not a finite length in metres"});
        }
    }
    const std::vector<TileRect> tiles = tile_rects(view.tiles);
    glm::vec2 origin(0.0F);
    std::uint32_t width = settings_.width;
    std::uint32_t height = settings_.height;
    if (settings_.origin) {
        origin = glm::floor(*settings_.origin);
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
    if (width > sim::k_rts_max_cells_per_side || height > sim::k_rts_max_cells_per_side) {
        return std::unexpected(core::Error{"rtsmap: " + std::to_string(width) + " x " + std::to_string(height) +
                                           " cells is over the limit of " +
                                           std::to_string(sim::k_rts_max_cells_per_side) + " per side"});
    }
    source_ = sim::RtsMapSource{};
    source_.width = width;
    source_.height = height;
    const auto fx = sim::fix_from_double(static_cast<double>(origin.x));
    const auto fz = sim::fix_from_double(static_cast<double>(origin.y));
    if (!fx || !fz) return std::unexpected(core::Error{"rtsmap: the origin is outside the simulation's range"});
    source_.origin = {*fx, *fz};
    if (!sim::rts_map_fits_world(source_.origin, width, height)) {
        return std::unexpected(core::Error{"rtsmap: the map lies outside the simulation's coordinate range"});
    }
    source_.params = settings_.params;
    source_.params.navmesh = settings_.navmesh != nullptr && settings_.navmesh->valid();
    const std::size_t cells = static_cast<std::size_t>(width) * height;
    source_.height_cm.assign(cells, 0);
    source_.blocked.assign(cells, 0);
    origin_x_ = origin.x;
    origin_z_ = origin.y;
    stamp_ = rts_map_scene_stamp(registry, view);
    blockers_ = static_blockers(registry);
    return {};
}

std::expected<bool, core::Error> RtsMapGatherer::step(entt::registry& registry, const RtsMapGatherView& view,
                                                      std::uint32_t max_rows) {
    // The gather spans frames: if anything it reads changed since it began
    // (or last restarted), what it has is a mix of two scenes. Start over.
    if (rts_map_scene_stamp(registry, view) != stamp_) {
        if (++restarts_ > k_max_restarts) {
            return std::unexpected(core::Error{"rtsmap: the scene kept changing while it was read (try again when it is still)"});
        }
        if (auto ok = begin(registry, view); !ok) return std::unexpected(ok.error());
        return false;
    }
    const bool navmesh_wanted = source_.params.navmesh;
    if (navmesh_wanted && (view.navmesh == nullptr || !view.navmesh->valid())) {
        return std::unexpected(core::Error{"rtsmap: the navmesh went away while the map was read"});
    }
    const std::vector<TileRect> tiles = tile_rects(view.tiles);
    const std::uint32_t width = source_.width;
    const std::uint32_t end_row = std::min(source_.height, row_ + std::max<std::uint32_t>(max_rows, 1U));
    // O(cells x blockers): an offline bake, run once per map in the editor or
    // over MCP, spread over frames by the job; a coarse blocker grid is the
    // fix if a map ever needs thousands of colliders (#611).
    for (std::uint32_t y = row_; y < end_row; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * width + x;
            const float cx = origin_x_ + static_cast<float>(x) + 0.5F;
            const float cz = origin_z_ + static_cast<float>(y) + 0.5F;
            float ground = 0.0F;
            if (!tiles.empty()) {
                const auto h = terrain_height(tiles, cx, cz);
                if (!h) {
                    source_.blocked[i] = 1; // off the terrain
                    continue;
                }
                ground = *h;
            }
            const auto cm = centimetres(ground);
            if (!cm) return std::unexpected(cm.error());
            source_.height_cm[i] = *cm;
            for (const RtsMapBlocker& b : blockers_) {
                if (cx < b.min_xz.x || cx > b.max_xz.x || cz < b.min_xz.y || cz > b.max_xz.y) continue;
                for (const float probe : k_blocker_probe_heights) {
                    if (inside(b, glm::vec3(cx, ground + probe, cz))) {
                        source_.blocked[i] = 1;
                        break;
                    }
                }
                if (source_.blocked[i] != 0U) break;
            }
            if (source_.blocked[i] == 0U && navmesh_wanted) {
                const auto near = view.navmesh->nearest_point(glm::vec3(cx, ground, cz));
                if (!near || glm::distance(glm::vec2(near->x, near->z), glm::vec2(cx, cz)) > k_navmesh_reach_m) {
                    source_.blocked[i] = 1;
                }
            }
        }
    }
    row_ = end_row;
    return row_ >= source_.height;
}

std::uint32_t RtsMapGatherer::progress_permille() const {
    return source_.height == 0U ? 0U : static_cast<std::uint32_t>(std::uint64_t{row_} * 1000U / source_.height);
}

std::expected<sim::RtsMapSource, core::Error> gather_rts_map_source(entt::registry& registry,
                                                                    std::span<const NavTerrainTile> terrain,
                                                                    const RtsMapBakeSettings& settings) {
    RtsMapGatherer gatherer(settings);
    const RtsMapGatherView view{terrain, settings.navmesh};
    if (auto ok = gatherer.begin(registry, view); !ok) return std::unexpected(ok.error());
    auto done = gatherer.step(registry, view, sim::k_rts_max_cells_per_side);
    if (!done) return std::unexpected(done.error());
    return gatherer.take();
}

} // namespace engine::scene
