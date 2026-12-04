// Baking an RtsMap from its integer sources (engine/sim/rts_map.hpp): cell
// costs, slope blocking, size-class passability by an exact distance
// transform, sector portals and the portal-to-portal costs inside sectors
// (docs/design/rts.md §6.1, §6.2). Integer only, in a fixed iteration order,
// so the bytes are the same on every platform.

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <queue>
#include <string>
#include <utility>

#include "engine/core/xxhash64.hpp"
#include "engine/sim/bytes.hpp"
#include "engine/sim/rts_map.hpp"

namespace engine::sim {

namespace {

constexpr std::uint32_t k_unreached = 0xFFFFFFFFU;

std::int64_t floor_div(std::int64_t a, std::int64_t b) { // b > 0
    std::int64_t q = a / b;
    if ((a % b) != 0 && a < 0) --q;
    return q;
}

// Meijster, Roerdink and Hesselink, "A General Algorithm for Computing
// Distance Transforms in Linear Time" (2000): the exact squared Euclidean
// distance, in cells, from every cell to the nearest set cell of `blocked`
// (cells outside the map are not obstacles). Exact integer arithmetic, so no
// platform differs.
std::vector<std::int64_t> distance_squared(const std::vector<std::uint8_t>& blocked, std::uint32_t w,
                                           std::uint32_t h) {
    const auto far = static_cast<std::int64_t>(w) + h; // beyond any real distance
    std::vector<std::int64_t> g(static_cast<std::size_t>(w) * h);
    for (std::uint32_t x = 0; x < w; ++x) { // phase 1: per column
        std::int64_t d = far;
        for (std::uint32_t y = 0; y < h; ++y) {
            const std::size_t i = static_cast<std::size_t>(y) * w + x;
            d = blocked[i] != 0U ? 0 : std::min(far, d + 1);
            g[i] = d;
        }
        d = far;
        for (std::uint32_t y = h; y-- > 0U;) {
            const std::size_t i = static_cast<std::size_t>(y) * w + x;
            d = blocked[i] != 0U ? 0 : std::min(far, d + 1);
            g[i] = std::min(g[i], d);
        }
    }
    std::vector<std::int64_t> out(g.size());
    std::vector<std::int64_t> s(w);
    std::vector<std::int64_t> t(w);
    for (std::uint32_t y = 0; y < h; ++y) { // phase 2: per row
        const std::int64_t* row = &g[static_cast<std::size_t>(y) * w];
        const auto f = [&](std::int64_t x, std::int64_t i) { return (x - i) * (x - i) + row[i] * row[i]; };
        const auto sep = [&](std::int64_t i, std::int64_t u) {
            return floor_div(u * u - i * i + row[u] * row[u] - row[i] * row[i], 2 * (u - i));
        };
        std::int64_t q = 0;
        s[0] = 0;
        t[0] = 0;
        for (std::int64_t u = 1; u < w; ++u) {
            while (q >= 0 && f(t[static_cast<std::size_t>(q)], s[static_cast<std::size_t>(q)]) >
                                 f(t[static_cast<std::size_t>(q)], u)) {
                --q;
            }
            if (q < 0) {
                q = 0;
                s[0] = u;
            } else {
                const std::int64_t span = 1 + sep(s[static_cast<std::size_t>(q)], u);
                if (span < w) {
                    ++q;
                    s[static_cast<std::size_t>(q)] = u;
                    t[static_cast<std::size_t>(q)] = span;
                }
            }
        }
        for (std::int64_t u = static_cast<std::int64_t>(w) - 1; u >= 0; --u) {
            out[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(u)] =
                f(u, s[static_cast<std::size_t>(q)]);
            if (q > 0 && u == t[static_cast<std::size_t>(q)]) --q;
        }
    }
    return out;
}

struct Cell {
    std::int32_t x;
    std::int32_t y;
};

// The anchor of a portal on the side that lies in `sector`.
Cell anchor_in(const RtsMap& map, const RtsPortal& p, std::uint32_t sector) {
    const auto sx = static_cast<std::int32_t>(p.sector % map.sectors_x());
    const auto sy = static_cast<std::int32_t>(p.sector / map.sectors_x());
    const auto mid = static_cast<std::int32_t>(p.start + (p.length - 1U) / 2U);
    const auto cells = static_cast<std::int32_t>(k_rts_sector_cells);
    const bool low_side = p.sector == sector;
    if (p.edge == 0U) return {(sx + 1) * cells - (low_side ? 1 : 0), sy * cells + mid};
    return {sx * cells + mid, (sy + 1) * cells - (low_side ? 1 : 0)};
}

// Shortest 8-connected distances from `from` inside one sector, over cells
// passable for `size_class`; k_unreached where none. `dist` is sector-local.
void sector_dijkstra(const RtsMap& map, std::uint32_t size_class, std::uint32_t sector, Cell from,
                     std::vector<std::uint32_t>& dist) {
    const auto cells = static_cast<std::int32_t>(k_rts_sector_cells);
    const auto x0 = static_cast<std::int32_t>(sector % map.sectors_x()) * cells;
    const auto y0 = static_cast<std::int32_t>(sector / map.sectors_x()) * cells;
    const auto x1 = std::min(x0 + cells, static_cast<std::int32_t>(map.width));
    const auto y1 = std::min(y0 + cells, static_cast<std::int32_t>(map.height));
    dist.assign(static_cast<std::size_t>(cells) * cells, k_unreached);
    const auto local = [&](std::int32_t x, std::int32_t y) {
        return static_cast<std::size_t>((y - y0) * cells + (x - x0));
    };
    using Entry = std::pair<std::uint32_t, std::uint32_t>; // (distance, local index): a total order
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    dist[local(from.x, from.y)] = 0;
    open.emplace(0U, static_cast<std::uint32_t>(local(from.x, from.y)));
    while (!open.empty()) {
        const auto [d, li] = open.top();
        open.pop();
        if (d != dist[li]) continue;
        const auto cx = x0 + static_cast<std::int32_t>(li % k_rts_sector_cells);
        const auto cy = y0 + static_cast<std::int32_t>(li / k_rts_sector_cells);
        for (std::int32_t dy = -1; dy <= 1; ++dy) {
            for (std::int32_t dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) continue;
                const std::int32_t nx = cx + dx;
                const std::int32_t ny = cy + dy;
                if (nx < x0 || ny < y0 || nx >= x1 || ny >= y1) continue;
                if (!map.passable(size_class, nx, ny)) continue;
                const bool diagonal = dx != 0 && dy != 0;
                // No corner cutting past a blocked cell.
                if (diagonal && (!map.passable(size_class, cx + dx, cy) || !map.passable(size_class, cx, cy + dy))) {
                    continue;
                }
                const std::uint32_t step = (diagonal ? k_rts_cost_diagonal : k_rts_cost_orthogonal) *
                                           map.cost[map.index(static_cast<std::uint32_t>(nx), static_cast<std::uint32_t>(ny))];
                const std::uint32_t nd = d + step;
                const std::size_t ni = local(nx, ny);
                if (nd < dist[ni]) {
                    dist[ni] = nd;
                    open.emplace(nd, static_cast<std::uint32_t>(ni));
                }
            }
        }
    }
}

} // namespace

std::vector<RtsPortal> derive_rts_portals(const RtsMap& map) {
    std::vector<RtsPortal> portals;
    const std::uint32_t sxn = map.sectors_x();
    const std::uint32_t syn = map.sectors_y();
    for (std::uint32_t sy = 0; sy < syn; ++sy) {
        for (std::uint32_t sx = 0; sx < sxn; ++sx) {
            const std::uint32_t sector = sy * sxn + sx;
            for (std::uint8_t edge = 0; edge < 2U; ++edge) {
                if (edge == 0U ? sx + 1U >= sxn : sy + 1U >= syn) continue;
                for (std::uint8_t c = 0; c < k_rts_size_classes; ++c) {
                    std::uint32_t run_start = 0;
                    std::uint32_t run_len = 0;
                    const auto flush = [&] {
                        if (run_len > 0U) {
                            portals.push_back({sector, edge, c, static_cast<std::uint16_t>(run_start),
                                                   static_cast<std::uint16_t>(run_len)});
                        }
                        run_len = 0;
                    };
                    for (std::uint32_t k = 0; k < k_rts_sector_cells; ++k) {
                        std::int32_t ax = 0, ay = 0, bx = 0, by = 0;
                        if (edge == 0U) {
                            ax = static_cast<std::int32_t>((sx + 1U) * k_rts_sector_cells - 1U);
                            bx = ax + 1;
                            ay = by = static_cast<std::int32_t>(sy * k_rts_sector_cells + k);
                        } else {
                            ay = static_cast<std::int32_t>((sy + 1U) * k_rts_sector_cells - 1U);
                            by = ay + 1;
                            ax = bx = static_cast<std::int32_t>(sx * k_rts_sector_cells + k);
                        }
                        if (map.passable(c, ax, ay) && map.passable(c, bx, by)) {
                            if (run_len == 0U) run_start = k;
                            ++run_len;
                        } else {
                            flush();
                        }
                    }
                    flush();
                }
            }
        }
    }
    return portals;
}

namespace {

// True when the bake should stop; also publishes progress.
bool stop_requested(RtsMapBakeControl* c, std::uint32_t permille) {
    if (c == nullptr) return false;
    c->progress.store(permille, std::memory_order_relaxed);
    return c->cancel.load(std::memory_order_relaxed);
}

bool build_links(RtsMap& map, RtsMapBakeControl* control) { // false: cancelled
    const std::uint32_t sector_count = map.sectors_x() * map.sectors_y();
    // The portals touching each sector, in index order.
    std::vector<std::vector<std::uint32_t>> touching(sector_count);
    for (std::uint32_t i = 0; i < map.portals.size(); ++i) {
        const RtsPortal& p = map.portals[i];
        touching[p.sector].push_back(i);
        touching[p.edge == 0U ? p.sector + 1U : p.sector + map.sectors_x()].push_back(i);
    }
    std::vector<std::uint32_t> dist;
    std::vector<RtsLink> sector_links;
    for (std::uint32_t sector = 0; sector < sector_count; ++sector) {
        if ((sector & 15U) == 0U &&
            stop_requested(control, 400U + static_cast<std::uint32_t>(600ULL * sector / sector_count))) {
            return false;
        }
        sector_links.clear();
        for (std::uint32_t c = 0; c < k_rts_size_classes; ++c) {
            std::vector<std::uint32_t> mine;
            for (const std::uint32_t i : touching[sector]) {
                if (map.portals[i].size_class == c) mine.push_back(i);
            }
            for (std::size_t m = 0; m + 1U < mine.size(); ++m) {
                sector_dijkstra(map, c, sector, anchor_in(map, map.portals[mine[m]], sector), dist);
                const auto x0 = static_cast<std::int32_t>(sector % map.sectors_x() * k_rts_sector_cells);
                const auto y0 = static_cast<std::int32_t>(sector / map.sectors_x() * k_rts_sector_cells);
                for (std::size_t n = m + 1U; n < mine.size(); ++n) {
                    const Cell to = anchor_in(map, map.portals[mine[n]], sector);
                    const std::uint32_t d =
                        dist[static_cast<std::size_t>((to.y - y0) * static_cast<std::int32_t>(k_rts_sector_cells) +
                                                      (to.x - x0))];
                    if (d != k_unreached) sector_links.push_back({sector, mine[m], mine[n], d});
                }
            }
        }
        // Classes were visited one after another; the file order is (a, b).
        std::stable_sort(sector_links.begin(), sector_links.end(), [](const RtsLink& l, const RtsLink& r) {
            return l.a != r.a ? l.a < r.a : l.b < r.b;
        });
        map.links.insert(map.links.end(), sector_links.begin(), sector_links.end());
    }
    return true;
}

} // namespace

std::expected<void, core::Error> validate_rts_map_source(const RtsMapSource& s) {
    if (s.width == 0U || s.height == 0U || s.width > k_rts_max_cells_per_side || s.height > k_rts_max_cells_per_side) {
        return std::unexpected(core::Error{"rtsmap: size " + std::to_string(s.width) + " x " +
                                           std::to_string(s.height) + " is outside 1.." +
                                           std::to_string(k_rts_max_cells_per_side) + " cells per side"});
    }
    const std::size_t cells = static_cast<std::size_t>(s.width) * s.height;
    if (s.height_cm.size() != cells || s.blocked.size() != cells) {
        return std::unexpected(core::Error{"rtsmap: height and blocked grids must hold width * height cells"});
    }
    if (!rts_map_fits_world(s.origin, s.width, s.height)) {
        return std::unexpected(core::Error{"rtsmap: the map lies outside the simulation's coordinate range"});
    }
    return {};
}

std::uint64_t rts_map_source_hash(const RtsMapSource& s) {
    ByteWriter w;
    w.u32(k_rts_map_magic);
    w.u32(k_rts_bake_revision);
    w.u32(s.width);
    w.u32(s.height);
    w.vec(s.origin);
    for (const std::uint16_t r : s.params.class_radius_cm) w.u16(r);
    w.u32(s.params.max_slope_cm_per_m);
    w.u8(s.params.navmesh ? 1U : 0U);
    for (const std::int32_t v : s.height_cm) w.i32(v);
    for (const std::uint8_t v : s.blocked) w.u8(v != 0U ? 1U : 0U);
    return core::xxhash64(w.bytes());
}

std::expected<RtsMap, core::Error> bake_rts_map(const RtsMapSource& s) { return bake_rts_map(s, nullptr); }

std::expected<RtsMap, core::Error> bake_rts_map(const RtsMapSource& s, RtsMapBakeControl* control) {
    const auto cancelled = [] { return std::unexpected(core::Error{k_rts_bake_cancelled}); };
    if (auto ok = validate_rts_map_source(s); !ok) return std::unexpected(ok.error());
    RtsMap map;
    map.width = s.width;
    map.height = s.height;
    map.origin = s.origin;
    map.class_radius_cm = s.params.class_radius_cm;
    map.max_slope_cm_per_m = s.params.max_slope_cm_per_m;
    map.flags = s.params.navmesh ? k_rts_map_uses_navmesh : 0;
    map.source_hash = rts_map_source_hash(s);
    map.height_cm = s.height_cm;
    const std::size_t cells = map.cell_count();
    map.cost.resize(cells);
    map.pass.assign(cells, 0);

    // Cost from the steepest drop to a 4-neighbour; steeper than the limit
    // blocks the cell.
    std::vector<std::uint8_t> obstacle(cells);
    for (std::uint32_t y = 0; y < s.height; ++y) {
        for (std::uint32_t x = 0; x < s.width; ++x) {
            const std::size_t i = map.index(x, y);
            std::int64_t steepest = 0;
            const auto look = [&](std::int32_t nx, std::int32_t ny) {
                if (!map.in_bounds(nx, ny)) return;
                const std::int64_t d = std::llabs(static_cast<std::int64_t>(s.height_cm[i]) -
                                                  s.height_cm[map.index(static_cast<std::uint32_t>(nx), static_cast<std::uint32_t>(ny))]);
                steepest = std::max(steepest, d);
            };
            look(static_cast<std::int32_t>(x) - 1, static_cast<std::int32_t>(y));
            look(static_cast<std::int32_t>(x) + 1, static_cast<std::int32_t>(y));
            look(static_cast<std::int32_t>(x), static_cast<std::int32_t>(y) - 1);
            look(static_cast<std::int32_t>(x), static_cast<std::int32_t>(y) + 1);
            map.cost[i] = static_cast<std::uint8_t>(
                std::clamp<std::int64_t>(1 + steepest / 4, k_rts_cost_min, k_rts_cost_max));
            obstacle[i] = (s.blocked[i] != 0U || steepest > static_cast<std::int64_t>(s.params.max_slope_cm_per_m)) ? 1U : 0U;
        }
    }

    if (stop_requested(control, 50U)) return cancelled();

    // A class fits where the nearest obstacle is at least its radius away
    // (§6.1: the static map eroded by the radius, a distance transform).
    const std::vector<std::int64_t> d2 = distance_squared(obstacle, s.width, s.height);
    if (stop_requested(control, 300U)) return cancelled();
    for (std::uint32_t c = 0; c < k_rts_size_classes; ++c) {
        const std::int64_t r = s.params.class_radius_cm[c];
        for (std::size_t i = 0; i < cells; ++i) {
            // d2 is in cells (1 m = 100 cm).
            if (obstacle[i] == 0U && d2[i] * 10000 >= r * r) map.pass[i] = static_cast<std::uint8_t>(map.pass[i] | (1U << c));
        }
    }
    if (stop_requested(control, 350U)) return cancelled();
    map.portals = derive_rts_portals(map);
    if (stop_requested(control, 400U)) return cancelled();
    if (!build_links(map, control)) return cancelled();
    if (control != nullptr) control->progress.store(1000U, std::memory_order_relaxed);
    return map;
}

} // namespace engine::sim
