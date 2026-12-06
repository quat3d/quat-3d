// Biome placement, the CPU reference (ROADMAP R14.4; engine/scene/biome_place.hpp):
// seams between tiles, each rule kind, spacing and density, stable recipe keys,
// bit-exact determinism, and the `biome` codec.
//
// Heights are built from texel indices with exact products (powers of two and
// small integers), so tiles that share texels hold the same bits.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <set>
#include <tuple>
#include <vector>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/biome.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/terrain/heightmap.hpp"
#include "support/expect_ok.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
namespace t = engine::terrain;
using nlohmann::json;

constexpr float k_tile_m = 64.0F;
constexpr std::uint32_t k_res = 65; // 1 m texels

// A ground function of the global texel lattice: a ramp rising toward +X
// (1/4 m per metre) with a wave across Z, exact in float.
bool g_ramp_only = false; // tests of aspect want one facing everywhere

float ground(std::int32_t gx, std::int32_t gz) {
    const float wave =
        g_ramp_only ? 0.0F : static_cast<float>((gz % 16 + 16) % 16) * 0.5F; // sawtooth 0..7.5 m
    return static_cast<float>(gx) * 0.25F + wave;
}

// A tile of the plain ramp (no wave): it faces -X everywhere.
t::Heightmap ramp_tile() {
    g_ramp_only = true;
    t::Heightmap m;
    m.resolution = k_res;
    m.tile_size_m = static_cast<float>(k_res - 1);
    m.heights.resize(static_cast<std::size_t>(k_res) * k_res);
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            m.heights[z * k_res + x] = ground(static_cast<std::int32_t>(x), static_cast<std::int32_t>(z));
        }
    }
    g_ramp_only = false;
    return m;
}

// Tile (tx, tz) of `size` texels per side (1 m apart), its heights from
// ground(); `fields` fills the vista maps with `field` per texel.
t::Heightmap tile(std::int32_t tx, std::int32_t tz, std::uint32_t res = k_res, bool fields = false,
                  glm::vec4 field = glm::vec4(0.5F)) {
    t::Heightmap m;
    m.resolution = res;
    m.tile_size_m = static_cast<float>(res - 1);
    m.heights.resize(static_cast<std::size_t>(res) * res);
    const auto origin = static_cast<std::int32_t>(res - 1);
    for (std::uint32_t z = 0; z < res; ++z) {
        for (std::uint32_t x = 0; x < res; ++x) {
            m.heights[z * res + x] = ground(tx * origin + static_cast<std::int32_t>(x),
                                            tz * origin + static_cast<std::int32_t>(z));
        }
    }
    if (fields) {
        m.fields.resolution = res;
        m.fields.texels.resize(static_cast<std::size_t>(res) * res * 4);
        for (std::size_t i = 0; i < static_cast<std::size_t>(res) * res; ++i) {
            for (int c = 0; c < 4; ++c) {
                m.fields.texels[i * 4 + c] = static_cast<std::uint16_t>(std::lround(field[c] * 65535.0F));
            }
        }
    }
    return m;
}

s::BiomeGround ground_of(const t::Heightmap& m, std::int32_t tx, std::int32_t tz) {
    return {&m, glm::vec3(static_cast<float>(tx), 0.0F, static_cast<float>(tz)) * m.tile_size_m};
}

s::BiomeRecipe meadow(float density = 0.2F) {
    s::BiomeRecipe r;
    r.name = "meadow";
    r.gltf_path = "assets/meshes/nature/bush.glb";
    r.density = density;
    return r;
}

std::vector<s::BiomePlacement> place(const s::Biome& b, const t::Heightmap& m, std::int32_t tx = 0,
                                     std::int32_t tz = 0, std::uint32_t recipe = 0) {
    std::vector<s::BiomePlacement> out;
    (void)s::biome_place_tile(b, recipe, ground_of(m, tx, tz), out);
    return out;
}

using Key = std::tuple<float, float, float>;
Key key_of(const s::BiomePlacement& p) { return {p.position.x, p.position.y, p.position.z}; }

TEST(BiomePlace, Pcg4dMatchesThePublishedAlgorithm) {
    // pcg4d of Jarzynski & Olano 2020, evaluated by hand for (0, 0, 0, 0):
    // v = 1013904223 in every lane, then two rounds of the lane mixing.
    const glm::uvec4 h = s::biome_pcg4d(glm::uvec4(0U));
    glm::uvec4 v(1013904223U);
    for (int round = 0; round < 2; ++round) {
        v.x += v.y * v.w;
        v.y += v.z * v.x;
        v.z += v.x * v.y;
        v.w += v.y * v.z;
        if (round == 0) v = v ^ (v >> 16U);
    }
    EXPECT_EQ(h, v);
    EXPECT_NE(s::biome_pcg4d({1U, 0U, 0U, 0U}), h);
}

// Tiles split the world without a seam: a 2x2 block of tiles places exactly
// what one tile covering the same square places, and no candidate lands in
// two tiles (half-open tile squares).
TEST(BiomePlace, TilesMeetWithoutSeams) {
    s::Biome b;
    b.recipes.push_back(meadow(0.3F));
    b.recipes[0].height = {.enabled = true, .min = 2.0F, .max = 20.0F, .soft = 2.0F};
    std::set<Key> split;
    std::uint32_t candidates = 0;
    for (std::int32_t tz = 0; tz < 2; ++tz) {
        for (std::int32_t tx = 0; tx < 2; ++tx) {
            const t::Heightmap m = tile(tx, tz);
            std::vector<s::BiomePlacement> out;
            candidates += s::biome_place_tile(b, 0, ground_of(m, tx, tz), out).candidates;
            for (const auto& p : out) EXPECT_TRUE(split.insert(key_of(p)).second) << "placed twice";
        }
    }
    const t::Heightmap whole = tile(0, 0, 2 * (k_res - 1) + 1);
    std::vector<s::BiomePlacement> big;
    const s::BiomeTileStats bs = s::biome_place_tile(b, 0, ground_of(whole, 0, 0), big);
    // The big tile's half-open square also excludes its far edges, which the
    // small tiles' far edges exclude too: the candidate sets match.
    EXPECT_EQ(candidates, bs.candidates);
    std::set<Key> joined;
    for (const auto& p : big) joined.insert(key_of(p));
    EXPECT_GT(joined.size(), 100U);
    EXPECT_EQ(split, joined);
}

// Clip rectangles that partition a tile place exactly what the whole tile
// does, and the candidate estimate tracks the count.
TEST(BiomePlace, ClipRectsPartitionATile) {
    s::Biome b;
    b.recipes.push_back(meadow(0.3F));
    const t::Heightmap m = tile(0, 0);
    const s::BiomeGround g = ground_of(m, 0, 0);
    std::vector<s::BiomePlacement> whole;
    const s::BiomeTileStats ws = s::biome_place_tile(b, 0, g, whole);
    const float cut = m.tile_size_m * 0.37F;
    std::set<Key> parts;
    std::uint32_t candidates = 0;
    for (const s::BiomeRect& r : {s::BiomeRect{.max = {cut, 1.0e30F}}, s::BiomeRect{.min = {cut, -1.0e30F}}}) {
        std::vector<s::BiomePlacement> out;
        candidates += s::biome_place_tile(b, 0, g, out, r).candidates;
        for (const auto& p : out) EXPECT_TRUE(parts.insert(key_of(p)).second);
    }
    std::set<Key> all;
    for (const auto& p : whole) all.insert(key_of(p));
    EXPECT_EQ(candidates, ws.candidates);
    EXPECT_EQ(parts, all);
    const double estimate = s::biome_candidate_estimate(b, 0, g);
    EXPECT_GE(estimate, static_cast<double>(ws.candidates)); // an upper bound
    EXPECT_LT(estimate, 1.2 * static_cast<double>(ws.candidates));
    // A sliver narrower than a cell still visits up to two cells across.
    std::vector<s::BiomePlacement> sliver;
    const s::BiomeRect thin{.min = {10.0F, -1.0e30F}, .max = {10.25F, 1.0e30F}};
    const s::BiomeTileStats ss = s::biome_place_tile(b, 0, g, sliver, thin);
    EXPECT_GE(s::biome_candidate_estimate(b, 0, g, thin), static_cast<double>(ss.candidates));
    EXPECT_EQ(s::biome_candidate_estimate(b, 0, g, s::BiomeRect{.min = {1.0e6F, 1.0e6F}}), 0.0);
}

TEST(BiomePlace, MinSpacingAndDensityHold) {
    s::Biome b;
    b.recipes.push_back(meadow(0.25F)); // one candidate per 2 m cell
    b.recipes[0].min_spacing = 1.5F;
    const t::Heightmap m = tile(0, 0);
    const auto ps = place(b, m);
    // Every candidate is kept (no rules): density x area.
    EXPECT_NEAR(static_cast<float>(ps.size()), 0.25F * k_tile_m * k_tile_m, 0.25F * k_tile_m * 4.0F);
    float closest = 1e9F;
    for (std::size_t i = 0; i < ps.size(); ++i) {
        for (std::size_t j = i + 1; j < ps.size(); ++j) {
            const glm::vec2 d(ps[i].position.x - ps[j].position.x, ps[i].position.z - ps[j].position.z);
            closest = std::min(closest, std::sqrt(glm::dot(d, d)));
        }
    }
    EXPECT_GE(closest, 1.5F - 1e-4F);
}

TEST(BiomePlace, HeightAndSlopeRulesFilter) {
    s::Biome b;
    b.recipes.push_back(meadow(0.5F));
    b.recipes[0].height = {.enabled = true, .min = 6.0F, .max = 10.0F};
    const t::Heightmap m = tile(0, 0);
    const auto ps = place(b, m);
    ASSERT_FALSE(ps.empty());
    for (const auto& p : ps) {
        EXPECT_GE(p.position.y, 6.0F - 1e-4F);
        EXPECT_LE(p.position.y, 10.0F + 1e-4F);
    }
    // The sawtooth's drop (7.5 m over 1 m) is steep; its rise is not.
    s::Biome steep;
    steep.recipes.push_back(meadow(0.5F));
    steep.recipes[0].slope = {.enabled = true, .min = 60.0F, .max = 90.0F};
    s::Biome gentle = steep;
    gentle.recipes[0].slope = {.enabled = true, .min = 0.0F, .max = 40.0F};
    const auto on_steep = place(steep, m);
    const auto on_gentle = place(gentle, m);
    EXPECT_GT(on_gentle.size(), 4 * on_steep.size());
    EXPECT_GT(on_steep.size(), 0U);
}

TEST(BiomePlace, AspectAndTreeLineFollowTheSlopeFacing) {
    const t::Heightmap m = ramp_tile(); // faces -X (it rises toward +X)
    s::Biome facing_west;
    facing_west.recipes.push_back(meadow(0.5F));
    facing_west.recipes[0].aspect = {.enabled = true, .facing_deg = 270.0F, .min_alignment = 0.5F, .soft = 0.0F};
    s::Biome facing_east = facing_west;
    facing_east.recipes[0].aspect.facing_deg = 90.0F;
    EXPECT_GT(place(facing_west, m).size(), 100U);
    EXPECT_EQ(place(facing_east, m).size(), 0U);

    // A tree line at 8 m: warm slopes (facing the warm side) carry trees
    // higher.
    s::Biome line;
    line.recipes.push_back(meadow(0.5F));
    line.recipes[0].tree_line = {.enabled = true, .altitude_m = 8.0F, .falloff_m = 0.0F,
                                 .warm_deg = 270.0F, .aspect_shift_m = 0.0F};
    const auto flat_line = place(line, m);
    for (const auto& p : flat_line) EXPECT_LT(p.position.y, 8.0F);
    line.recipes[0].tree_line.aspect_shift_m = 8.0F;
    const auto warm_line = place(line, m);
    EXPECT_GT(warm_line.size(), flat_line.size());
    float top = 0.0F;
    for (const auto& p : warm_line) top = std::max(top, p.position.y);
    EXPECT_GT(top, 8.0F);
}

TEST(BiomePlace, FieldRulesNeedVistaTiles) {
    s::Biome b;
    b.recipes.push_back(meadow(0.5F));
    b.recipes[0].flow = {.enabled = true, .min = 0.6F, .max = 1.0F}; // stream beds only
    const t::Heightmap dry = tile(0, 0, k_res, true, glm::vec4(0.2F, 0.5F, 0.5F, 0.5F));
    const t::Heightmap wet = tile(0, 0, k_res, true, glm::vec4(0.8F, 0.5F, 0.5F, 0.5F));
    const t::Heightmap classic = tile(0, 0);
    EXPECT_EQ(place(b, dry).size(), 0U);
    EXPECT_GT(place(b, wet).size(), 100U);
    EXPECT_EQ(place(b, classic).size(), place(b, wet).size()) << "classic tiles skip field rules";
}

TEST(BiomePlace, ClusteringThinsInPatches) {
    s::Biome b;
    b.recipes.push_back(meadow(0.5F));
    const t::Heightmap m = tile(0, 0);
    const std::size_t all = place(b, m).size();
    b.recipes[0].cluster = {.scale_m = 16.0F, .strength = 1.0F};
    const std::size_t clustered = place(b, m).size();
    EXPECT_LT(clustered, all * 3 / 4);
    EXPECT_GT(clustered, all / 4);
}

// A recipe's placements depend on its name, not its position in the list:
// adding or reordering recipes moves nothing.
TEST(BiomePlace, RecipeKeysSurviveReordering) {
    s::Biome b;
    b.recipes.push_back(meadow(0.2F));
    s::BiomeRecipe pines = meadow(0.05F);
    pines.name = "pines";
    const t::Heightmap m = tile(0, 0);
    const auto alone = place(b, m);
    b.recipes.insert(b.recipes.begin(), pines);
    const auto after = place(b, m, 0, 0, 1);
    ASSERT_EQ(alone.size(), after.size());
    for (std::size_t i = 0; i < alone.size(); ++i) EXPECT_EQ(key_of(alone[i]), key_of(after[i]));
    EXPECT_NE(place(b, m, 0, 0, 0).size(), alone.size()); // pines differ
}

// Bit-exact on every platform (CI runs this on Linux, Windows and macOS).
// Update the reference only with an intended algorithm change.
TEST(BiomePlace, DeterministicBits) {
    s::Biome b;
    b.seed = 42;
    b.recipes.push_back(meadow(0.3F));
    s::BiomeRecipe& r = b.recipes[0];
    r.min_spacing = 1.0F;
    r.scale_range = {0.5F, 1.5F};
    r.align_to_normal = 0.5F;
    r.base_offset = -0.25F;
    r.slope = {.enabled = true, .min = 0.0F, .max = 45.0F, .soft = 10.0F};
    r.aspect = {.enabled = true, .facing_deg = 250.0F, .min_alignment = -0.5F, .soft = 0.5F};
    r.tree_line = {.enabled = true, .altitude_m = 30.0F, .falloff_m = 3.0F, .warm_deg = 200.0F,
                   .aspect_shift_m = 2.0F};
    r.cluster = {.scale_m = 9.0F, .strength = 0.6F};
    const t::Heightmap m = tile(1, -1, k_res, true, glm::vec4(0.3F, 0.6F, 0.1F, 0.55F));
    const auto ps = place(b, m, 1, -1);
    ASSERT_GT(ps.size(), 50U);
    std::uint64_t h = 1469598103934665603ULL;
    const auto add = [&](float v) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        h = (h ^ bits) * 1099511628211ULL;
    };
    for (const auto& p : ps) {
        add(p.position.x);
        add(p.position.y);
        add(p.position.z);
        add(p.rotation.w);
        add(p.rotation.x);
        add(p.rotation.y);
        add(p.rotation.z);
        add(p.scale);
    }
    EXPECT_EQ(ps.size(), 430U) << "count reference";
    // R14.4 PR 2 moved every division and sqrt to det_float's rcp / rsqrt,
    // which the GPU reproduces bit for bit (the count did not change).
    EXPECT_EQ(h, 17867654275440218449ULL) << "reference hash (update only for an intended change)";
}

// Two recipes: sparse trees that clear 4 m around them, dense shrubs under.
s::Biome woodland() {
    s::Biome b;
    b.seed = 5;
    s::BiomeRecipe trees = meadow(0.04F); // 5 m cells: 4 m is under 3 cells
    trees.name = "trees";
    trees.priority = 1;
    trees.clearance_m = 4.0F;
    s::BiomeRecipe shrubs = meadow(0.6F);
    shrubs.name = "shrubs";
    b.recipes = {trees, shrubs};
    return b;
}

// Competition crosses tile edges exactly: 2x2 tiles, each looking up
// competitors on all four, place (and leave pending on the block's rim) what
// one big tile does; no shrub stands within a tree's clearance; and recipes
// of equal priority do not compete.
TEST(BiomePlace, CompetitionClearsGroundAcrossTileEdges) {
    const s::Biome b = woodland();
    std::vector<t::Heightmap> maps;
    for (std::int32_t tz = 0; tz < 2; ++tz) {
        for (std::int32_t tx = 0; tx < 2; ++tx) maps.push_back(tile(tx, tz));
    }
    std::vector<s::BiomeGround> world;
    for (std::size_t i = 0; i < 4; ++i) {
        world.push_back(ground_of(maps[i], static_cast<std::int32_t>(i % 2), static_cast<std::int32_t>(i / 2)));
    }
    std::set<Key> split;
    std::vector<s::BiomePlacement> trees;
    std::uint32_t suppressed = 0;
    std::uint32_t pending = 0; // on the block's outer rim, whose competitors lie off it
    for (const s::BiomeGround& g : world) {
        std::vector<s::BiomePlacement> out;
        (void)s::biome_place_tile(b, 0, g, trees, {}, world);
        const s::BiomeTileStats st = s::biome_place_tile(b, 1, g, out, {}, world);
        suppressed += st.suppressed;
        pending += st.pending;
        for (const auto& p : out) EXPECT_TRUE(split.insert(key_of(p)).second);
    }
    EXPECT_GT(trees.size(), 10U);
    EXPECT_GT(suppressed, 50U);
    const t::Heightmap whole = tile(0, 0, 2 * (k_res - 1) + 1);
    const s::BiomeGround big = ground_of(whole, 0, 0);
    std::vector<s::BiomePlacement> joined_list;
    const s::BiomeTileStats bs = s::biome_place_tile(b, 1, big, joined_list, {}, std::span(&big, 1));
    EXPECT_EQ(bs.suppressed, suppressed);
    EXPECT_EQ(bs.pending, pending);
    EXPECT_GT(pending, 0U);
    std::set<Key> joined;
    for (const auto& p : joined_list) joined.insert(key_of(p));
    EXPECT_EQ(split, joined);
    for (const auto& shrub : joined_list) {
        for (const auto& tree : trees) {
            const glm::vec2 d(shrub.position.x - tree.position.x, shrub.position.z - tree.position.z);
            EXPECT_GE(glm::dot(d, d), 16.0F) << "a shrub inside a tree's clearance";
        }
    }
    // Equal priority: independent recipes.
    s::Biome tie = b;
    tie.recipes[1].priority = 1;
    std::vector<s::BiomePlacement> free_shrubs;
    const s::BiomeTileStats ts = s::biome_place_tile(tie, 1, big, free_shrubs, {}, std::span(&big, 1));
    EXPECT_EQ(ts.suppressed, 0U);
    EXPECT_EQ(ts.pending, 0U);
    EXPECT_EQ(free_shrubs.size(), joined_list.size() + bs.suppressed + bs.pending);
    EXPECT_EQ(s::biome_contest_cells(b, 0), 0U);
    EXPECT_GT(s::biome_contest_cells(b, 1), 0U);
    EXPECT_LE(s::biome_contest_cells(b, 1), 49U);
}

// Without its neighbours a tile leaves the candidates near its edges whose
// competitors stand across them pending: never placed then removed. What it
// does place is exactly what it places with the neighbours resident.
TEST(BiomePlace, CompetitorsOnMissingTilesLeaveCandidatesPending) {
    const s::Biome b = woodland();
    const t::Heightmap centre = tile(0, 0);
    std::vector<t::Heightmap> maps;
    std::vector<s::BiomeGround> world;
    for (std::int32_t tz = -1; tz <= 1; ++tz) {
        for (std::int32_t tx = -1; tx <= 1; ++tx) maps.push_back(tile(tx, tz));
    }
    for (std::size_t i = 0; i < 9; ++i) {
        world.push_back(ground_of(maps[i], static_cast<std::int32_t>(i % 3) - 1, static_cast<std::int32_t>(i / 3) - 1));
    }
    const s::BiomeGround g = ground_of(centre, 0, 0);
    std::vector<s::BiomePlacement> alone;
    std::vector<s::BiomePlacement> full;
    const s::BiomeTileStats sa = s::biome_place_tile(b, 1, g, alone);
    const s::BiomeTileStats sf = s::biome_place_tile(b, 1, g, full, {}, world);
    EXPECT_GT(sa.pending, 0U);
    EXPECT_EQ(sf.pending, 0U);
    EXPECT_EQ(sa.kept + sa.suppressed + sa.pending, sf.kept + sf.suppressed);
    std::set<Key> with;
    for (const auto& p : full) with.insert(key_of(p));
    for (const auto& p : alone) EXPECT_TRUE(with.contains(key_of(p))) << "placed alone but not with neighbours";
    // Pending candidates lie within the largest clearance (4 m) of an edge.
    std::set<Key> mine;
    for (const auto& p : alone) mine.insert(key_of(p));
    for (const auto& p : full) {
        if (mine.contains(key_of(p))) continue;
        const float edge = std::min({p.position.x, p.position.z, k_tile_m - p.position.x, k_tile_m - p.position.z});
        EXPECT_LT(edge, 4.0F);
    }
}

// Streaming order does not matter: a 3x3 region loaded in different orders
// (one with the centre's neighbours arriving last) ends with the same
// placements, and at every step what is placed is a subset of the final set
// (nothing is placed and later removed).
TEST(BiomePlace, PlacementsDoNotDependOnTileLoadOrder) {
    const s::Biome b = woodland();
    std::vector<t::Heightmap> maps;
    std::vector<s::BiomeGround> tiles;
    maps.reserve(9);
    for (std::int32_t tz = -1; tz <= 1; ++tz) {
        for (std::int32_t tx = -1; tx <= 1; ++tx) maps.push_back(tile(tx, tz));
    }
    for (std::size_t i = 0; i < 9; ++i) {
        tiles.push_back(ground_of(maps[i], static_cast<std::int32_t>(i % 3) - 1, static_cast<std::int32_t>(i / 3) - 1));
    }
    // Every recipe on every resident tile, competitors among the resident.
    const auto placed = [&](const std::vector<s::BiomeGround>& resident) {
        std::set<Key> out;
        for (const s::BiomeGround& g : resident) {
            for (std::uint32_t i = 0; i < b.recipes.size(); ++i) {
                std::vector<s::BiomePlacement> ps;
                (void)s::biome_place_tile(b, i, g, ps, {}, resident);
                for (const auto& p : ps) out.insert(key_of(p));
            }
        }
        return out;
    };
    const std::set<Key> reference = placed(tiles);
    ASSERT_GT(reference.size(), 500U);
    const std::vector<std::vector<std::size_t>> orders = {
        {0, 1, 2, 3, 4, 5, 6, 7, 8},
        {8, 7, 6, 5, 4, 3, 2, 1, 0},
        {4, 0, 2, 6, 8, 1, 3, 5, 7}, // the centre first, its edge neighbours last
        {1, 3, 4, 5, 7, 0, 2, 6, 8},
    };
    for (const auto& order : orders) {
        std::vector<s::BiomeGround> resident;
        std::set<Key> before;
        for (const std::size_t i : order) {
            resident.push_back(tiles[i]);
            const std::set<Key> now = placed(resident);
            for (const Key& k : before) EXPECT_TRUE(now.contains(k)) << "a placement disappeared";
            for (const Key& k : now) EXPECT_TRUE(reference.contains(k)) << "placed, but not in the final set";
            before = now;
        }
        EXPECT_EQ(before, reference);
    }
}

// Half-open ownership, exactly on an edge: two tiles meeting at a
// candidate's own x put it on the tile whose minimum edge it is (the +x
// tile), never on both; so do two clip rectangles meeting there.
TEST(BiomePlace, ACandidateOnATileEdgeBelongsToTheTileAtItsMinimum) {
    s::Biome b;
    b.recipes.push_back(meadow(0.3F)); // no rules: every candidate is kept
    const t::Heightmap whole = tile(0, 0);
    const s::BiomeGround g = ground_of(whole, 0, 0);
    std::vector<s::BiomePlacement> all;
    (void)s::biome_place_tile(b, 0, g, all);
    const auto it = std::ranges::find_if(all, [](const s::BiomePlacement& p) {
        return p.position.x > 20.0F && p.position.x < 40.0F && p.position.z > 20.0F && p.position.z < 40.0F;
    });
    ASSERT_NE(it, all.end());
    const float edge = it->position.x;
    const float z = it->position.z;
    const auto holds_it = [&](const std::vector<s::BiomePlacement>& ps) {
        return std::ranges::any_of(ps, [&](const s::BiomePlacement& p) { return p.position.x == edge && p.position.z == z; });
    };
    // Tiles [edge - 64, edge) and [edge, edge + 64) (heights do not matter here).
    const s::BiomeGround west{&whole, glm::vec3(edge - k_tile_m, 0.0F, 0.0F)};
    const s::BiomeGround east{&whole, glm::vec3(edge, 0.0F, 0.0F)};
    std::vector<s::BiomePlacement> w;
    std::vector<s::BiomePlacement> e;
    (void)s::biome_place_tile(b, 0, west, w);
    (void)s::biome_place_tile(b, 0, east, e);
    EXPECT_FALSE(holds_it(w)) << "the candidate on the edge was placed by the tile it bounds from above";
    EXPECT_TRUE(holds_it(e)) << "the candidate on the edge was placed by neither tile";
    // The same split by clip rectangles of one tile.
    std::vector<s::BiomePlacement> lo;
    std::vector<s::BiomePlacement> hi;
    (void)s::biome_place_tile(b, 0, g, lo, s::BiomeRect{.max = {edge, 1.0e30F}});
    (void)s::biome_place_tile(b, 0, g, hi, s::BiomeRect{.min = {edge, -1.0e30F}});
    EXPECT_FALSE(holds_it(lo));
    EXPECT_TRUE(holds_it(hi));
    EXPECT_EQ(lo.size() + hi.size(), all.size());
}

// Competition is strict: a competitor at exactly the clearance radius
// (d^2 == r^2 in float) does not suppress; one float further out it does.
TEST(BiomePlace, ACompetitorExactlyAtTheClearanceDoesNotSuppress) {
    s::Biome b;
    b.seed = 9;
    s::BiomeRecipe trees = meadow(0.01F); // 10 m cells: clearances up to 30 m
    trees.name = "trees";
    trees.priority = 1;
    s::BiomeRecipe shrubs = meadow(0.5F);
    shrubs.name = "shrubs";
    b.recipes = {trees, shrubs};
    const t::Heightmap whole = tile(0, 0, 2 * (k_res - 1) + 1); // 128 m, nothing pending inside
    const s::BiomeGround g = ground_of(whole, 0, 0);
    std::vector<s::BiomePlacement> tree_list;
    std::vector<s::BiomePlacement> shrub_list;
    (void)s::biome_place_tile(b, 0, g, tree_list);
    (void)s::biome_place_tile(b, 1, g, shrub_list); // trees clear nothing yet
    ASSERT_GT(tree_list.size(), 20U);
    // A shrub whose nearest tree is at a distance d with an exact float r
    // (r * r == d^2) and whose next tree is beyond the next float above r.
    const auto d2 = [](const s::BiomePlacement& tree, const s::BiomePlacement& shrub) {
        const float dx = tree.position.x - shrub.position.x;
        const float dz = tree.position.z - shrub.position.z;
        return dx * dx + dz * dz; // as the competition test forms it
    };
    float radius = 0.0F;
    const s::BiomePlacement* target = nullptr;
    for (const s::BiomePlacement& shrub : shrub_list) {
        if (shrub.position.x < 40.0F || shrub.position.x > 88.0F || shrub.position.z < 40.0F ||
            shrub.position.z > 88.0F) {
            continue;
        }
        std::vector<float> ds;
        for (const s::BiomePlacement& tree : tree_list) ds.push_back(d2(tree, shrub));
        std::ranges::sort(ds);
        const float r = std::sqrt(ds[0]);
        for (const float cand : {std::nextafter(r, 0.0F), r, std::nextafter(r, 100.0F)}) {
            const float up = std::nextafter(cand, 100.0F);
            if (cand * cand == ds[0] && up * up < ds[1] && cand > 0.5F && cand < 25.0F) {
                radius = cand;
                break;
            }
        }
        if (radius > 0.0F) {
            target = &shrub;
            break;
        }
    }
    ASSERT_NE(target, nullptr) << "no shrub with an exactly representable clearance";
    const auto placed_with = [&](float clearance) {
        s::Biome c = b;
        c.recipes[0].clearance_m = clearance;
        std::vector<s::BiomePlacement> out;
        (void)s::biome_place_tile(c, 1, g, out);
        return std::ranges::any_of(out, [&](const s::BiomePlacement& p) {
            return p.position.x == target->position.x && p.position.z == target->position.z;
        });
    };
    EXPECT_TRUE(placed_with(radius)) << "a competitor exactly at the clearance suppressed";
    EXPECT_FALSE(placed_with(std::nextafter(radius, 100.0F))) << "a competitor inside the clearance did not";
}

TEST(BiomeCodec, RoundTripsAndRejectsMalformedRecipes) {
    entt::registry r;
    const entt::entity e = r.create();
    const json in = json::parse(R"({"seed": 9, "recipes": [
        {"name": "pines", "gltf_path": "assets/meshes/nature/conifer_spruce.glb", "density": 0.04,
         "min_spacing": 3, "height": [400, 1800, 50], "slope": [0, 30], "flow": [0.2, 0.7, 0.1],
         "aspect": {"facing": 180, "min_alignment": 0.2}, "tree_line": {"altitude": 1700, "falloff": 120,
         "warm": 180, "aspect_shift": 150}, "cluster": {"scale": 40, "strength": 0.5},
         "scale": [0.8, 1.3], "wind_scale": 0.8, "lod_bias": 0.5, "priority": 2, "clearance": 6}]})");
    ASSERT_OK(s::apply_component(r, e, "biome", in, true));
    const s::Biome& b = r.get<s::Biome>(e);
    ASSERT_EQ(b.recipes.size(), 1U);
    EXPECT_EQ(b.seed, 9U);
    EXPECT_TRUE(b.recipes[0].height.enabled);
    EXPECT_FLOAT_EQ(b.recipes[0].height.soft, 50.0F);
    EXPECT_TRUE(b.recipes[0].slope.enabled);
    EXPECT_FLOAT_EQ(b.recipes[0].slope.soft, 0.0F);
    EXPECT_FALSE(b.recipes[0].wear.enabled);
    EXPECT_TRUE(b.recipes[0].tree_line.enabled);
    EXPECT_FLOAT_EQ(b.recipes[0].tree_line.aspect_shift_m, 150.0F);
    EXPECT_EQ(b.recipes[0].priority, 2);
    EXPECT_FLOAT_EQ(b.recipes[0].clearance_m, 6.0F);
    const json out = s::encode_components(r, e)["biome"];
    EXPECT_EQ(out["recipes"][0]["height"], json::array({400.0, 1800.0, 50.0}));
    EXPECT_TRUE(out["recipes"][0]["wear"].is_null());

    // A second entity decodes the encoding to the same component.
    const entt::entity e2 = r.create();
    ASSERT_OK(s::apply_component(r, e2, "biome", out, true));
    EXPECT_EQ(s::encode_components(r, e2)["biome"], out);

    for (const char* bad : {R"({"recipes": [{"density": 50}]})", R"({"recipes": [{"slope": [10, 5]}]})",
                            R"({"recipes": [{"height": [0, 1, -1]}]})", R"({"recipes": [{"aspect": {"facing": 999}}]})",
                            R"({"recipes": [{"nope": 1}]})", R"({"recipes": 3})",
                            // 3 cells of 1/sqrt(0.25) = 2 m reach 6 m, not 7.
                            R"({"recipes": [{"density": 0.25, "clearance": 7}]})",
                            R"({"recipes": [{"priority": 1.5}]})", R"({"recipes": [{"density": -1}]})",
                            R"({"recipes": [{"clearance": -1}]})", R"({"recipes": [{"height": [0, 1, -0.5]}]})",
                            R"({"recipes": [{"height": [0, 1, 2, 3]}]})"}) {
        const entt::entity x = r.create();
        EXPECT_FALSE(s::apply_component(r, x, "biome", json::parse(bad), true)) << bad;
    }
    // Duplicate names would share one random stream: refused, naming both.
    const entt::entity dup = r.create();
    const auto refused = s::apply_component(r, dup, "biome",
                                            json::parse(R"({"recipes": [{"name": "fir"}, {"name": ""}, {"name": ""},
                                                                        {"name": "fir"}]})"),
                                            true);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find(R"(recipe names must be unique: "fir" is recipes[0] and recipes[3])"),
              std::string::npos)
        << refused.error().message;
}

} // namespace
} // namespace quat::test
