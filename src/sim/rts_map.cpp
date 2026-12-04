// The *.rtsmap file: canonical bytes, defensive parse, hash and stale check
// (engine/sim/rts_map.hpp). The bake itself is in rts_map_bake.cpp.

#include "engine/sim/rts_map.hpp"

#include <algorithm>
#include <limits>
#include <string>

#include "engine/core/xxhash64.hpp"
#include "engine/sim/bytes.hpp"
#include "engine/sim/world.hpp"

namespace engine::sim {

namespace {

constexpr std::size_t k_portal_bytes = 10; // u32 sector, u8 edge, u8 class, u16 start, u16 length
constexpr std::size_t k_link_bytes = 16;   // 4 x u32
constexpr std::size_t k_cell_bytes = 6;    // u8 pass, u8 cost, i32 height

std::unexpected<core::Error> bad(const std::string& what) {
    return std::unexpected(core::Error{"rtsmap: " + what});
}

// Sector indices a portal joins; the second is invalid (UINT32_MAX) when the
// edge has no neighbour.
std::uint32_t neighbour_sector(const RtsMap& map, const RtsPortal& p) {
    const std::uint32_t sx = p.sector % map.sectors_x();
    const std::uint32_t sy = p.sector / map.sectors_x();
    if (p.edge == 0) return sx + 1U < map.sectors_x() ? p.sector + 1U : std::numeric_limits<std::uint32_t>::max();
    return sy + 1U < map.sectors_y() ? p.sector + map.sectors_x() : std::numeric_limits<std::uint32_t>::max();
}

bool portal_key_less(const RtsPortal& a, const RtsPortal& b) {
    if (a.sector != b.sector) return a.sector < b.sector;
    if (a.edge != b.edge) return a.edge < b.edge;
    if (a.size_class != b.size_class) return a.size_class < b.size_class;
    return a.start < b.start;
}

bool link_key_less(const RtsLink& a, const RtsLink& b) {
    if (a.sector != b.sector) return a.sector < b.sector;
    if (a.a != b.a) return a.a < b.a;
    return a.b < b.b;
}

void write_body(const RtsMap& map, ByteWriter& w) {
    w.u32(k_rts_map_magic);
    w.u16(k_rts_map_version);
    w.u16(map.flags);
    w.u32(map.width);
    w.u32(map.height);
    w.vec(map.origin);
    for (const std::uint16_t r : map.class_radius_cm) w.u16(r);
    w.u32(map.max_slope_cm_per_m);
    w.u64(map.source_hash);
    for (const std::uint8_t v : map.pass) w.u8(v);
    for (const std::uint8_t v : map.cost) w.u8(v);
    for (const std::int32_t v : map.height_cm) w.i32(v);
    w.u32(static_cast<std::uint32_t>(map.portals.size()));
    for (const RtsPortal& p : map.portals) {
        w.u32(p.sector);
        w.u8(p.edge);
        w.u8(p.size_class);
        w.u16(p.start);
        w.u16(p.length);
    }
    w.u32(static_cast<std::uint32_t>(map.links.size()));
    for (const RtsLink& l : map.links) {
        w.u32(l.sector);
        w.u32(l.a);
        w.u32(l.b);
        w.u32(l.cost);
    }
}

} // namespace

std::vector<std::byte> write_rts_map(const RtsMap& map) {
    ByteWriter w;
    write_body(map, w);
    const std::uint64_t h = core::xxhash64(w.bytes());
    w.u64(h);
    return w.take();
}

std::uint64_t rts_map_hash(const RtsMap& map) {
    ByteWriter w;
    write_body(map, w);
    return core::xxhash64(w.bytes());
}

std::expected<RtsMap, core::Error> parse_rts_map(std::span<const std::byte> bytes) {
    if (bytes.size() < 8U) return bad("file is too short");
    const auto body = bytes.first(bytes.size() - 8U);
    ByteReader tail(bytes.last(8U));
    if (tail.u64() != core::xxhash64(body)) return bad("hash mismatch (corrupt file)");

    ByteReader r(body);
    if (r.u32() != k_rts_map_magic) return bad("not an rtsmap file");
    const std::uint16_t version = r.u16();
    if (r.ok() && version != k_rts_map_version) return bad("unsupported version " + std::to_string(version));
    RtsMap map;
    map.flags = r.u16();
    if (r.ok() && (map.flags & ~k_rts_map_uses_navmesh) != 0U) return bad("unknown flags");
    map.width = r.u32();
    map.height = r.u32();
    map.origin = r.vec();
    for (std::uint16_t& radius : map.class_radius_cm) radius = r.u16();
    map.max_slope_cm_per_m = r.u32();
    map.source_hash = r.u64();
    if (!r.ok()) return bad("truncated header");
    if (map.width == 0U || map.height == 0U || map.width > k_rts_max_cells_per_side ||
        map.height > k_rts_max_cells_per_side) {
        return bad("size " + std::to_string(map.width) + " x " + std::to_string(map.height) +
                   " is outside 1.." + std::to_string(k_rts_max_cells_per_side));
    }
    if (!rts_map_fits_world(map.origin, map.width, map.height)) return bad("the map lies outside the simulation's coordinate range");

    const std::size_t cells = map.cell_count();
    if (r.remaining() / k_cell_bytes < cells) return bad("truncated grids");
    map.pass.resize(cells);
    map.cost.resize(cells);
    map.height_cm.resize(cells);
    for (std::uint8_t& v : map.pass) v = r.u8();
    for (std::uint8_t& v : map.cost) v = r.u8();
    for (std::int32_t& v : map.height_cm) v = r.i32();
    for (const std::uint8_t v : map.pass) {
        if ((v >> k_rts_size_classes) != 0U) return bad("passability has bits beyond the size classes");
    }
    for (const std::uint8_t v : map.cost) {
        if (v < k_rts_cost_min || v > k_rts_cost_max) return bad("a cell cost is outside 1..254");
    }

    const std::uint32_t portal_count = r.u32();
    if (!r.ok() || portal_count > r.remaining() / k_portal_bytes) return bad("portal count exceeds the file");
    map.portals.resize(portal_count);
    const std::uint32_t sector_count = map.sectors_x() * map.sectors_y();
    for (std::uint32_t i = 0; i < portal_count; ++i) {
        RtsPortal& p = map.portals[i];
        p.sector = r.u32();
        p.edge = r.u8();
        p.size_class = r.u8();
        p.start = r.u16();
        p.length = r.u16();
        if (!r.ok()) return bad("truncated portals");
        if (p.sector >= sector_count) return bad("portal " + std::to_string(i) + " names a sector out of range");
        if (p.edge > 1U || p.size_class >= k_rts_size_classes) {
            return bad("portal " + std::to_string(i) + " has a bad edge or size class");
        }
        if (neighbour_sector(map, p) == std::numeric_limits<std::uint32_t>::max()) {
            return bad("portal " + std::to_string(i) + " leaves the map");
        }
        // The run lies along the sector's rows (edge 0) or columns (edge 1);
        // in the last row or column of sectors that is shorter than 32.
        const std::uint32_t sector_origin = (p.edge == 0U ? (p.sector / map.sectors_x()) * k_rts_sector_cells
                                                          : (p.sector % map.sectors_x()) * k_rts_sector_cells);
        const std::uint32_t extent = std::min(k_rts_sector_cells, (p.edge == 0U ? map.height : map.width) - sector_origin);
        if (p.length == 0U || static_cast<std::uint32_t>(p.start) + p.length > extent) {
            return bad("portal " + std::to_string(i) + " has a bad run");
        }
        if (i > 0U && !portal_key_less(map.portals[i - 1U], p)) return bad("portals are not in order");
    }

    // The portals are a pure function of the grid: a file whose portals differ
    // (a run past passable cells, a missing or extra run, a duplicate, another
    // order) was not baked from its own grid, and the path finder indexes with
    // them.
    if (map.portals != derive_rts_portals(map)) return bad("the portals do not match the grid");

    const std::uint32_t link_count = r.u32();
    if (!r.ok() || link_count > r.remaining() / k_link_bytes) return bad("link count exceeds the file");
    map.links.resize(link_count);
    for (std::uint32_t i = 0; i < link_count; ++i) {
        RtsLink& l = map.links[i];
        l.sector = r.u32();
        l.a = r.u32();
        l.b = r.u32();
        l.cost = r.u32();
        if (!r.ok()) return bad("truncated links");
        if (l.sector >= sector_count || l.a >= l.b || l.b >= portal_count) {
            return bad("link " + std::to_string(i) + " is out of range");
        }
        const RtsPortal& pa = map.portals[l.a];
        const RtsPortal& pb = map.portals[l.b];
        const auto touches = [&](const RtsPortal& p) {
            return p.sector == l.sector || neighbour_sector(map, p) == l.sector;
        };
        if (!touches(pa) || !touches(pb) || pa.size_class != pb.size_class) {
            return bad("link " + std::to_string(i) + " joins portals that do not share its sector");
        }
        if (i > 0U && !link_key_less(map.links[i - 1U], l)) return bad("links are not in order");
    }
    if (!r.at_end()) return bad("trailing bytes");
    return map;
}

bool rts_map_fits_world(FixVec2 origin, std::uint32_t width, std::uint32_t height) {
    const std::int64_t limit = SimWorld::k_max_coordinate_raw;
    const std::int64_t far_x = static_cast<std::int64_t>(origin.x.raw()) + static_cast<std::int64_t>(width) * Fix32::k_one_raw;
    const std::int64_t far_y = static_cast<std::int64_t>(origin.y.raw()) + static_cast<std::int64_t>(height) * Fix32::k_one_raw;
    return SimWorld::in_world(origin) && far_x <= limit && far_y <= limit;
}

bool rts_map_is_stale(const RtsMap& map, const RtsMapSource& source) {
    return map.source_hash != rts_map_source_hash(source);
}

} // namespace engine::sim
