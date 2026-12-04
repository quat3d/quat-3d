// The baked RTS map (ROADMAP G21.0b, docs/design/rts.md §4.5, §6.1, §6.2):
// the bake's passability against a brute-force reference, portals and their
// costs, the file round trip, the stale check, malformed input and the
// cross-OS golden hash of a baked test map.

#include <cstdint>
#include <cstdlib>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/xxhash64.hpp"
#include "engine/sim/bytes.hpp"
#include "engine/sim/rts_map.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::sim;

s::RtsMapSource flat_source(std::uint32_t w, std::uint32_t h) {
    s::RtsMapSource src;
    src.width = w;
    src.height = h;
    src.origin = {s::Fix32::from_int(-3), s::Fix32::from_int(5)};
    src.height_cm.assign(static_cast<std::size_t>(w) * h, 1000);
    src.blocked.assign(static_cast<std::size_t>(w) * h, 0);
    return src;
}

void block_rect(s::RtsMapSource& src, std::uint32_t x0, std::uint32_t y0, std::uint32_t x1, std::uint32_t y1) {
    for (std::uint32_t y = y0; y < y1; ++y) {
        for (std::uint32_t x = x0; x < x1; ++x) src.blocked[static_cast<std::size_t>(y) * src.width + x] = 1;
    }
}

// The integer test map the golden hash covers: rolling heights from an
// integer formula, a wall with a 2-cell gap, a block, a cliff.
s::RtsMapSource golden_source() {
    s::RtsMapSource src = flat_source(100, 70);
    for (std::uint32_t y = 0; y < src.height; ++y) {
        for (std::uint32_t x = 0; x < src.width; ++x) {
            const auto v = static_cast<std::int32_t>((x * 37U + y * 91U + x * y) % 29U);
            src.height_cm[static_cast<std::size_t>(y) * src.width + x] = 1000 + v * 3 + static_cast<std::int32_t>(x) * 2;
        }
    }
    block_rect(src, 40, 0, 42, 30);
    block_rect(src, 40, 32, 42, 70);
    block_rect(src, 10, 10, 18, 14);
    for (std::uint32_t y = 50; y < 70; ++y) src.height_cm[static_cast<std::size_t>(y) * src.width + 80] += 400;
    return src;
}

// Passable for class c where no obstacle lies within the class radius
// (cell-centre distances; the reference for the distance transform).
bool reference_passable(const s::RtsMapSource& src, const std::vector<std::uint8_t>& obstacle, std::uint32_t c,
                        std::int32_t x, std::int32_t y) {
    const std::int64_t r = src.params.class_radius_cm[c];
    for (std::int32_t oy = 0; oy < static_cast<std::int32_t>(src.height); ++oy) {
        for (std::int32_t ox = 0; ox < static_cast<std::int32_t>(src.width); ++ox) {
            if (obstacle[static_cast<std::size_t>(oy) * src.width + static_cast<std::size_t>(ox)] == 0U) continue;
            const std::int64_t dx = ox - x;
            const std::int64_t dy = oy - y;
            if ((dx * dx + dy * dy) * 10000 < r * r) return false;
        }
    }
    return true;
}

} // namespace

TEST(RtsMap, ErosionMatchesABruteForceDistanceCheck) {
    // Pseudo-random obstacles from an integer LCG: the distance transform
    // must agree with the O(n^2) definition on every cell and class.
    s::RtsMapSource src = flat_source(45, 38);
    std::uint32_t state = 12345;
    for (std::uint8_t& b : src.blocked) {
        state = state * 1664525U + 1013904223U;
        b = ((state >> 24U) % 23U) == 0U ? 1U : 0U;
    }
    auto map = s::bake_rts_map(src);
    ASSERT_OK(map);
    for (std::uint32_t c = 0; c < s::k_rts_size_classes; ++c) {
        for (std::int32_t y = 0; y < 38; ++y) {
            for (std::int32_t x = 0; x < 45; ++x) {
                EXPECT_EQ(map->passable(c, x, y), reference_passable(src, src.blocked, c, x, y))
                    << "class " << c << " cell " << x << "," << y;
            }
        }
    }
}

TEST(RtsMap, NarrowPassagesCloseForBigClasses) {
    s::RtsMapSource src = flat_source(64, 32);
    block_rect(src, 30, 0, 33, 15); // a wall with a two-cell gap at y = 15, 16
    block_rect(src, 30, 17, 33, 32);
    auto map = s::bake_rts_map(src);
    ASSERT_OK(map);
    EXPECT_TRUE(map->passable(0, 31, 15)); // infantry (0.5 m) fit through
    EXPECT_FALSE(map->passable(1, 31, 15)); // a 1.5 m vehicle does not
    EXPECT_TRUE(map->passable(1, 10, 15));
    EXPECT_FALSE(map->passable(0, 31, 5)); // the wall itself
    EXPECT_FALSE(map->passable(0, -1, 0)); // out of bounds
    EXPECT_FALSE(map->passable(9, 0, 0));  // no such class
}

TEST(RtsMap, SteepCellsBlockAndCostRisesWithSlope) {
    s::RtsMapSource src = flat_source(16, 16);
    for (std::uint32_t y = 0; y < 16; ++y) {
        for (std::uint32_t x = 8; x < 16; ++x) src.height_cm[y * 16U + x] += 40 * static_cast<std::int32_t>(x - 7U);
    }
    src.height_cm[2U * 16U + 2U] += 500; // a spike: 500 cm in one metre
    auto map = s::bake_rts_map(src);
    ASSERT_OK(map);
    EXPECT_EQ(map->cost[0], 1); // flat
    EXPECT_GT(map->cost[10], map->cost[0]); // sloped
    EXPECT_FALSE(map->passable(0, 2, 2));   // over the 119 cm / m limit
    EXPECT_TRUE(map->passable(0, 10, 8));
    for (const std::uint8_t c : map->cost) {
        EXPECT_GE(c, s::k_rts_cost_min);
        EXPECT_LE(c, s::k_rts_cost_max);
    }
}

TEST(RtsMap, OpenMapHasOnePortalPerEdgeAndClass) {
    auto map = s::bake_rts_map(flat_source(64, 64)); // 2 x 2 sectors
    ASSERT_OK(map);
    // Each of the four sectors' east/south edges that has a neighbour:
    // sector 0 (east, south), sector 1 (south), sector 2 (east) = 4 edges.
    EXPECT_EQ(map->portals.size(), 4U * s::k_rts_size_classes);
    for (const s::RtsPortal& p : map->portals) {
        EXPECT_EQ(p.start, 0);
        EXPECT_EQ(p.length, 32);
    }
}

TEST(RtsMap, WallsSplitPortalRuns) {
    s::RtsMapSource src = flat_source(64, 64);
    block_rect(src, 30, 8, 34, 24); // across the east edge of sector 0, rows 8..23
    auto map = s::bake_rts_map(src);
    ASSERT_OK(map);
    std::vector<s::RtsPortal> east;
    for (const s::RtsPortal& p : map->portals) {
        if (p.sector == 0U && p.edge == 0U && p.size_class == 0U) east.push_back(p);
    }
    ASSERT_EQ(east.size(), 2U);
    EXPECT_EQ(east[0].start, 0);
    EXPECT_EQ(east[0].length, 8);
    EXPECT_EQ(east[1].start, 24);
    EXPECT_EQ(east[1].length, 8);
}

TEST(RtsMap, LinksAreExactEightConnectedCosts) {
    auto map = s::bake_rts_map(flat_source(64, 64));
    ASSERT_OK(map);
    // Sector 0's class-0 portals: east (anchor 31,15) and south (anchor
    // 15,31). Sixteen diagonal steps over cost-1 cells: 16 * 14.
    std::uint32_t east = 0, south = 0;
    for (std::uint32_t i = 0; i < map->portals.size(); ++i) {
        const s::RtsPortal& p = map->portals[i];
        if (p.sector == 0U && p.size_class == 0U) (p.edge == 0U ? east : south) = i;
    }
    bool found = false;
    for (const s::RtsLink& l : map->links) {
        if (l.sector == 0U && l.a == east && l.b == south) {
            EXPECT_EQ(l.cost, 16U * s::k_rts_cost_diagonal);
            found = true;
        }
    }
    EXPECT_TRUE(found);
}

TEST(RtsMap, NoLinkWhereAWallSeparatesTwoPortals) {
    s::RtsMapSource src = flat_source(64, 64);
    block_rect(src, 0, 20, 32, 23); // a wall across sector 0, rows 20..22
    auto map = s::bake_rts_map(src);
    ASSERT_OK(map);
    std::vector<std::uint32_t> east;
    std::uint32_t south = 0;
    for (std::uint32_t i = 0; i < map->portals.size(); ++i) {
        const s::RtsPortal& p = map->portals[i];
        if (p.sector != 0U || p.size_class != 0U) continue;
        if (p.edge == 0U) east.push_back(i);
        else south = i;
    }
    ASSERT_EQ(east.size(), 2U); // rows 0..19 and 23..31
    const auto has_link = [&](std::uint32_t a, std::uint32_t b) {
        for (const s::RtsLink& l : map->links) {
            if (l.sector == 0U && l.a == a && l.b == b) return true;
        }
        return false;
    };
    EXPECT_FALSE(has_link(east[0], south)); // the wall is between them
    EXPECT_TRUE(has_link(east[1], south));
}

TEST(RtsMap, WriteParseRoundTripsAndHashesTheBody) {
    auto map = s::bake_rts_map(golden_source());
    ASSERT_OK(map);
    const std::vector<std::byte> bytes = s::write_rts_map(*map);
    auto parsed = s::parse_rts_map(bytes);
    ASSERT_OK(parsed);
    EXPECT_EQ(parsed->width, map->width);
    EXPECT_EQ(parsed->pass, map->pass);
    EXPECT_EQ(parsed->cost, map->cost);
    EXPECT_EQ(parsed->height_cm, map->height_cm);
    EXPECT_EQ(parsed->portals, map->portals);
    EXPECT_EQ(parsed->links, map->links);
    EXPECT_EQ(s::write_rts_map(*parsed), bytes);
    // The map's hash is the file's trailing xxhash64.
    EXPECT_EQ(s::rts_map_hash(*map), engine::core::xxhash64(std::span(bytes).first(bytes.size() - 8U)));
    EXPECT_EQ(s::rts_map_hash(*parsed), s::rts_map_hash(*map));
}

TEST(RtsMap, BakingTwiceGivesTheSameBytes) {
    EXPECT_EQ(s::write_rts_map(*s::bake_rts_map(golden_source())), s::write_rts_map(*s::bake_rts_map(golden_source())));
}

TEST(RtsMap, StaleCheckSeesEverySourceChange) {
    s::RtsMapSource src = golden_source();
    auto map = s::bake_rts_map(src);
    ASSERT_OK(map);
    EXPECT_FALSE(s::rts_map_is_stale(*map, src));
    s::RtsMapSource edited = src;
    edited.height_cm[100] += 1;
    EXPECT_TRUE(s::rts_map_is_stale(*map, edited));
    edited = src;
    edited.blocked[7] = 1;
    EXPECT_TRUE(s::rts_map_is_stale(*map, edited));
    edited = src;
    edited.params.class_radius_cm[3] = 700;
    EXPECT_TRUE(s::rts_map_is_stale(*map, edited));
    edited = src;
    edited.params.navmesh = true;
    EXPECT_TRUE(s::rts_map_is_stale(*map, edited));
    edited = src;
    edited.params.max_slope_cm_per_m = 80;
    EXPECT_TRUE(s::rts_map_is_stale(*map, edited));
    edited = src;
    edited.origin.x = s::Fix32::from_int(1);
    EXPECT_TRUE(s::rts_map_is_stale(*map, edited));
    // Any non-zero blocked byte means blocked: the same map.
    edited = src;
    edited.blocked[41] = edited.blocked[41] != 0U ? 7U : 0U;
    EXPECT_FALSE(s::rts_map_is_stale(*map, edited));
}

TEST(RtsMap, SourceValidationNamesTheProblem) {
    s::RtsMapSource src = flat_source(8, 8);
    src.height_cm.pop_back();
    EXPECT_FALSE(s::bake_rts_map(src));
    src = flat_source(8, 8);
    src.width = 0;
    EXPECT_FALSE(s::bake_rts_map(src));
    src = flat_source(8, 8);
    src.width = s::k_rts_max_cells_per_side + 1U;
    EXPECT_FALSE(s::bake_rts_map(src));
    src = flat_source(8, 8);
    src.origin.x = s::Fix32::from_raw(std::int32_t{1} << 30);
    EXPECT_FALSE(s::bake_rts_map(src));
}

namespace {

// Rewrites the trailing hash, so a mutation reaches the structural checks
// instead of being stopped by the integrity check.
std::vector<std::byte> rehash(std::vector<std::byte> bytes) {
    const auto h = engine::core::xxhash64(std::span(bytes).first(bytes.size() - 8U));
    for (std::size_t k = 0; k < 8U; ++k) bytes[bytes.size() - 8U + k] = static_cast<std::byte>((h >> (8U * k)) & 0xFFU);
    return bytes;
}

void put_u32(std::vector<std::byte>& bytes, std::size_t at, std::uint32_t v) {
    for (std::size_t k = 0; k < 4U; ++k) bytes[at + k] = static_cast<std::byte>((v >> (8U * k)) & 0xFFU);
}

} // namespace

TEST(RtsMapParse, EveryTruncationFailsCleanly) {
    s::RtsMapSource src = flat_source(40, 33);
    block_rect(src, 20, 0, 22, 20);
    const std::vector<std::byte> bytes = s::write_rts_map(*s::bake_rts_map(src));
    for (std::size_t n = 0; n < bytes.size(); n += 7U) {
        EXPECT_FALSE(s::parse_rts_map(std::span(bytes).first(n))) << "length " << n;
        // Even with a hash that matches what is left.
        if (n > 8U) {
            const std::vector<std::byte> cut(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(n));
            EXPECT_FALSE(s::parse_rts_map(rehash(cut))) << n;
        }
    }
    EXPECT_TRUE(s::parse_rts_map(bytes));
}

TEST(RtsMapParse, CorruptionIsCaughtByTheHash) {
    std::vector<std::byte> bytes = s::write_rts_map(*s::bake_rts_map(flat_source(40, 40)));
    for (std::size_t at = 0; at < bytes.size(); at += 53U) {
        auto copy = bytes;
        copy[at] = static_cast<std::byte>(static_cast<unsigned>(copy[at]) ^ 0x10U);
        EXPECT_FALSE(s::parse_rts_map(copy)) << "byte " << at;
    }
}

TEST(RtsMapParse, LyingHeadersAndCountsAreRefused) {
    const std::vector<std::byte> good = s::write_rts_map(*s::bake_rts_map(flat_source(64, 64)));
    ASSERT_TRUE(s::parse_rts_map(good));
    const auto mutate = [&](std::size_t at, std::uint32_t v) {
        auto copy = good;
        put_u32(copy, at, v);
        return s::parse_rts_map(rehash(copy));
    };
    EXPECT_FALSE(mutate(0, 0x12345678U));          // magic
    EXPECT_FALSE(mutate(4, 0x00010007U));          // an unknown version and unknown flags
    EXPECT_FALSE(mutate(4, 0x00020001U));          // unknown flags
    EXPECT_FALSE(mutate(8, 0xFFFFFFFFU));          // width: absurd, would overflow a size
    EXPECT_FALSE(mutate(8, 5000U));                // width beyond the cap
    EXPECT_FALSE(mutate(12, 0U));                  // height zero
    EXPECT_FALSE(mutate(16, 0x7FFFFFFFU));         // origin outside the world
    // The portal count follows the grids: the header is 8 + 8 + 8 + 8 + 4 + 8 = 44 bytes.
    const std::size_t counts = 44U + 64U * 64U * 6U;
    EXPECT_FALSE(mutate(counts, 0xFFFFFFFFU));     // more portals than bytes
    EXPECT_FALSE(mutate(counts, 1U));              // fewer than the file holds: trailing bytes
    // A portal on a sector that does not exist.
    EXPECT_FALSE(mutate(counts + 4U, 99U));
    // A pass byte with a bit beyond the size classes; a cost of zero.
    auto copy = good;
    copy[44] = static_cast<std::byte>(0x80);
    EXPECT_FALSE(s::parse_rts_map(rehash(copy)));
    copy = good;
    copy[44 + 64 * 64] = static_cast<std::byte>(0);
    EXPECT_FALSE(s::parse_rts_map(rehash(copy)));
    EXPECT_FALSE(s::parse_rts_map({}));
}

TEST(RtsMapParse, PortalRunsStayInsideTheMapInPartialSectors) {
    // 40 x 33 cells: the bottom sector row holds one row of cells.
    const s::RtsMapSource src = flat_source(40, 33);
    const auto good_map = s::bake_rts_map(src);
    ASSERT_OK(good_map);
    std::vector<std::byte> good = s::write_rts_map(*good_map);
    std::size_t index = good_map->portals.size();
    for (std::size_t i = 0; i < good_map->portals.size(); ++i) {
        const s::RtsPortal& p = good_map->portals[i];
        if (p.sector == 2U && p.edge == 0U && p.size_class == 0U) index = i;
    }
    ASSERT_LT(index, good_map->portals.size());
    EXPECT_EQ(good_map->portals[index].length, 1);
    const std::size_t counts = 44U + 40U * 33U * 6U;
    const std::size_t length_at = counts + 4U + index * 10U + 8U;
    auto copy = good;
    copy[length_at] = static_cast<std::byte>(5); // five rows in a sector with one
    EXPECT_FALSE(s::parse_rts_map(rehash(copy)));
    EXPECT_TRUE(s::parse_rts_map(good));
}

namespace {

// Writes a baked map after `edit` changed its in-memory portals or links, so
// the file is internally hashed but inconsistent with its own grid.
template <typename Edit>
std::vector<std::byte> crafted(Edit edit) {
    s::RtsMapSource src = flat_source(64, 64);
    block_rect(src, 30, 8, 34, 24); // two portal runs on sector 0's east edge
    auto map = s::bake_rts_map(src);
    EXPECT_TRUE(map.has_value());
    edit(*map);
    return s::write_rts_map(*map);
}

} // namespace

TEST(RtsMapParse, EveryInconsistentPortalOrLinkIsRefused) {
    EXPECT_TRUE(s::parse_rts_map(crafted([](s::RtsMap&) {})));
    // Portals.
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { std::swap(m.portals[0], m.portals[1]); })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.portals.insert(m.portals.begin() + 1, m.portals[0]); })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.portals.erase(m.portals.begin()); })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.portals[0].length = 31; }))); // runs over the wall
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.portals[0].start = 1; })));   // shifted run
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.portals[0].size_class = 3; })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.portals[0].sector = 3; })));  // leaves the map
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.portals[0].edge = 2; })));
    // Links.
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { std::swap(m.links[0], m.links[1]); })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.links.insert(m.links.begin() + 1, m.links[0]); })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { std::swap(m.links[0].a, m.links[0].b); })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.links[0].b = 100000; })));
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) { m.links[0].sector = 3; }))); // not a sector its portals touch
    EXPECT_FALSE(s::parse_rts_map(crafted([](s::RtsMap& m) {
        // A link joining portals of different size classes.
        std::uint32_t other = 0;
        for (std::uint32_t i = 0; i < m.portals.size(); ++i) {
            if (m.portals[i].sector == m.links[0].sector && m.portals[i].size_class != m.portals[m.links[0].a].size_class) other = i;
        }
        m.links[0].b = std::max(other, m.links[0].a + 1U);
    })));
}

// The cross-platform determinism check (docs/design/rts.md §4.5): a map
// baked from integer sources hashes to the same values on Linux (clang,
// libc++), Windows (MSVC) and macOS (Apple clang, arm64). The values were
// computed on Linux. A change is a change to the bake's output: update them
// only on purpose, and say why in the PR. Modelled on sim_golden_test.cpp.
TEST(RtsMapGolden, BakedMapHashesMatchOnEveryPlatform) {
    const s::RtsMapSource src = golden_source();
    auto map = s::bake_rts_map(src);
    ASSERT_OK(map);
    constexpr std::uint64_t k_source_hash = 0xf1857b86489cd0b2ULL;
    constexpr std::uint64_t k_map_hash = 0x6b35ca52b26a053bULL;
    constexpr std::size_t k_portals = 80;
    constexpr std::size_t k_links = 144;
    EXPECT_EQ(map->portals.size(), k_portals);
    EXPECT_EQ(map->links.size(), k_links);
    EXPECT_EQ(s::rts_map_source_hash(src), k_source_hash) << std::hex << "got 0x" << s::rts_map_source_hash(src);
    EXPECT_EQ(s::rts_map_hash(*map), k_map_hash) << std::hex << "got 0x" << s::rts_map_hash(*map);
}
