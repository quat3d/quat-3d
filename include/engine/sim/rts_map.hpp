#pragma once

// The baked RTS map (ROADMAP G21.0b, docs/design/rts.md §4.5, §6.1, §6.2):
// the only map data the simulation reads. Float terrain, colliders and the
// navmesh are turned into this once, at bake time, so lockstep peers share
// identical inputs whatever GPU or float library produced the drawn terrain.
//
// Everything here is integer. A map holds:
//   - the movement grid: 1 m cells with a passability bitmask (one bit per
//     size class), a terrain cost 1..254 and a height in integer centimetres;
//   - 32 x 32-cell sectors, and per size class the portals (maximal runs of
//     passable cells along a sector edge) with the shortest-path cost
//     between every pair of portals inside a sector (integer, 8-connected,
//     10 per orthogonal step and 14 per diagonal step times the cost of the
//     cell entered, no corner cutting);
//   - the hash of the integer sources it was baked from (the stale check)
//     and its own xxhash64 (the value lockstep peers compare).
//
// File layout (little-endian, ByteWriter's encoding): u32 magic "QRTM",
// u16 version, u16 flags, u32 width, u32 height, i32 origin_x, i32 origin_z
// (Fix32 raw, metres, the map's minimum corner), 4 x u16 class radius (cm),
// u32 max_slope_cm_per_m, u64 source_hash, then the grids (u8 pass, u8 cost, i32 height_cm, each
// width * height, row-major), u32 portal count + portals, u32 link count +
// links, and last the u64 xxhash64 of every byte before it. Files are
// untrusted: parse_rts_map checks every count against the dimensions and the
// bytes remaining, every index against its range, and the trailing hash.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "engine/core/error.hpp"
#include "engine/sim/fixed.hpp"

namespace engine::sim {

inline constexpr std::uint32_t k_rts_map_magic = 0x4D545251U; // "QRTM"
inline constexpr std::uint16_t k_rts_map_version = 1;
// Bump when the bake's results change for the same sources (cost formula,
// erosion rule, portal rules): it is part of the source hash, so existing
// maps read as stale instead of silently differing from a fresh bake.
inline constexpr std::uint32_t k_rts_bake_revision = 1;
// RtsMap::flags: the bake agreed with the navmesh (the stale check then needs
// it again).
inline constexpr std::uint16_t k_rts_map_uses_navmesh = 1;
inline constexpr std::uint32_t k_rts_sector_cells = 32;
inline constexpr std::uint32_t k_rts_size_classes = 4;
// 4 km² maps are the design target (§18 Q9): 4096 x 4096 cells.
inline constexpr std::uint32_t k_rts_max_cells_per_side = 4096;
inline constexpr std::uint8_t k_rts_cost_min = 1;
inline constexpr std::uint8_t k_rts_cost_max = 254;
inline constexpr std::uint32_t k_rts_cost_orthogonal = 10;
inline constexpr std::uint32_t k_rts_cost_diagonal = 14;
// Not a path cost: a portal pair with no route inside its sector has no link.

// A run of passable cells along the border between two adjacent sectors, for
// one size class. `sector` is the sector on the low side; `edge` 0 joins it
// to the sector to its east (the run lies along rows, `start` is a row offset
// inside the sector), 1 to the sector south of it (along columns, `start` a
// column offset). Both cells of every pair across the edge are passable.
struct RtsPortal {
    std::uint32_t sector = 0;
    std::uint8_t edge = 0;
    std::uint8_t size_class = 0;
    std::uint16_t start = 0;
    std::uint16_t length = 0;

    friend bool operator==(const RtsPortal&, const RtsPortal&) = default;
};

// The cost of crossing one sector between two of its portals (indices into
// RtsMap::portals, a < b), for the portals' size class. Costs are the exact
// 8-connected shortest path between the portals' anchor cells on this
// sector's side: the middle cell of the run.
struct RtsLink {
    std::uint32_t sector = 0;
    std::uint32_t a = 0;
    std::uint32_t b = 0;
    std::uint32_t cost = 0;

    friend bool operator==(const RtsLink&, const RtsLink&) = default;
};

struct RtsMap {
    std::uint32_t width = 0;  // cells
    std::uint32_t height = 0; // cells
    FixVec2 origin;           // world position (metres) of the minimum corner
    std::array<std::uint16_t, k_rts_size_classes> class_radius_cm{};
    std::uint32_t max_slope_cm_per_m = 0;
    std::uint16_t flags = 0;
    std::uint64_t source_hash = 0;

    std::vector<std::uint8_t> pass;       // bit c: passable for size class c
    std::vector<std::uint8_t> cost;       // 1..254
    std::vector<std::int32_t> height_cm;  // integer centimetres
    std::vector<RtsPortal> portals;       // sorted by (sector, edge, size_class, start)
    std::vector<RtsLink> links;           // sorted by (sector, a, b)

    [[nodiscard]] std::uint32_t sectors_x() const { return (width + k_rts_sector_cells - 1U) / k_rts_sector_cells; }
    [[nodiscard]] std::uint32_t sectors_y() const { return (height + k_rts_sector_cells - 1U) / k_rts_sector_cells; }
    [[nodiscard]] std::size_t cell_count() const { return static_cast<std::size_t>(width) * height; }
    [[nodiscard]] bool in_bounds(std::int32_t x, std::int32_t y) const {
        return x >= 0 && y >= 0 && static_cast<std::uint32_t>(x) < width && static_cast<std::uint32_t>(y) < height;
    }
    [[nodiscard]] std::size_t index(std::uint32_t x, std::uint32_t y) const {
        return static_cast<std::size_t>(y) * width + x;
    }
    // Out-of-bounds cells are impassable.
    [[nodiscard]] bool passable(std::uint32_t size_class, std::int32_t x, std::int32_t y) const {
        return size_class < k_rts_size_classes && in_bounds(x, y) &&
               ((pass[index(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y))] >> size_class) & 1U) != 0U;
    }
    [[nodiscard]] std::uint32_t sector_of(std::uint32_t x, std::uint32_t y) const {
        return (y / k_rts_sector_cells) * sectors_x() + (x / k_rts_sector_cells);
    }
};

// What a bake reads: integer sources only. The scene layer fills these from
// terrain, colliders and the navmesh (engine/scene/rts_map_bake.hpp).
struct RtsMapBakeParams {
    // Radius of each size class in centimetres: infantry 0.5 m, light
    // vehicle 1.5 m, heavy 3 m and one for the game (§6.1).
    std::array<std::uint16_t, k_rts_size_classes> class_radius_cm = {50, 150, 300, 600};
    // Cells steeper than this are impassable: height difference to a
    // 4-neighbour in centimetres per metre (119 is 50 degrees).
    std::uint32_t max_slope_cm_per_m = 119;
    // The bake agreed with a navmesh (the scene layer decides what that
    // does); recorded in the map as a flag.
    bool navmesh = false;

    friend bool operator==(const RtsMapBakeParams&, const RtsMapBakeParams&) = default;
};

struct RtsMapSource {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    FixVec2 origin;
    std::vector<std::int32_t> height_cm; // width * height
    std::vector<std::uint8_t> blocked;   // width * height, non-zero: no unit may stand here
    RtsMapBakeParams params;
};

// Progress and cancellation of a bake running on another thread (G21.0b.3).
// The worker writes `phase` and `rows_done` / `rows_total` (rows of sectors:
// gathering counts the sector rows of cells it has sampled, baking the sector
// rows whose portal links it has built) and stops at the next row after
// `cancel` is set; the owner reads them from any thread.
struct RtsMapBakeProgress {
    enum class Phase : std::uint8_t { gather, bake };
    std::atomic<bool> cancel{false};
    std::atomic<Phase> phase{Phase::gather};
    std::atomic<std::uint32_t> rows_done{0};
    std::atomic<std::uint32_t> rows_total{0};

    // Starts a phase of `rows` rows.
    void begin(Phase p, std::uint32_t rows) {
        phase.store(p, std::memory_order_relaxed);
        rows_done.store(0, std::memory_order_relaxed);
        rows_total.store(rows, std::memory_order_relaxed);
    }
    [[nodiscard]] bool cancelled() const { return cancel.load(std::memory_order_relaxed); }
};

// The error message of a bake that stopped on `cancel`.
inline constexpr const char* k_rts_bake_cancelled = "rtsmap: cancelled";

// True when a map of these cells, from `origin`, stays inside the
// simulation's coordinate range (SimWorld::in_world).
[[nodiscard]] bool rts_map_fits_world(FixVec2 origin, std::uint32_t width, std::uint32_t height);

// Checks the dimensions and array sizes (what bake_rts_map relies on).
[[nodiscard]] std::expected<void, core::Error> validate_rts_map_source(const RtsMapSource& source);

// The hash of a source's canonical bytes: what RtsMap::source_hash holds, and
// what the stale check compares with a fresh gather.
[[nodiscard]] std::uint64_t rts_map_source_hash(const RtsMapSource& source);

// The portals the grid implies, in file order (what the bake stores, and what
// the parser requires a file's portals to equal).
[[nodiscard]] std::vector<RtsPortal> derive_rts_portals(const RtsMap& map);

// Bakes the grid, the sectors, the portals and their links. Deterministic:
// the same source gives the same bytes on every platform.
// `progress` (optional) is updated as the bake runs and can cancel it (the
// error then says k_rts_bake_cancelled); the bytes do not depend on it.
[[nodiscard]] std::expected<RtsMap, core::Error> bake_rts_map(const RtsMapSource& source,
                                                              RtsMapBakeProgress* progress = nullptr);

// Canonical bytes, ending with the map's xxhash64.
[[nodiscard]] std::vector<std::byte> write_rts_map(const RtsMap& map);
// The xxhash64 lockstep peers compare (the file's trailing value).
[[nodiscard]] std::uint64_t rts_map_hash(const RtsMap& map);
[[nodiscard]] std::expected<RtsMap, core::Error> parse_rts_map(std::span<const std::byte> bytes);

// True when `map` was not baked from exactly `source`.
[[nodiscard]] bool rts_map_is_stale(const RtsMap& map, const RtsMapSource& source);

} // namespace engine::sim
