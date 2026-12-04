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
    EXPECT_NEAR(estimate, static_cast<double>(ws.candidates), 0.05 * estimate);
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
    EXPECT_EQ(h, 399377458529156020ULL) << "reference hash (update only for an intended change)";
}

TEST(BiomeCodec, RoundTripsAndRejectsMalformedRecipes) {
    entt::registry r;
    const entt::entity e = r.create();
    const json in = json::parse(R"({"seed": 9, "recipes": [
        {"name": "pines", "gltf_path": "assets/meshes/nature/conifer_spruce.glb", "density": 0.04,
         "min_spacing": 3, "height": [400, 1800, 50], "slope": [0, 30], "flow": [0.2, 0.7, 0.1],
         "aspect": {"facing": 180, "min_alignment": 0.2}, "tree_line": {"altitude": 1700, "falloff": 120,
         "warm": 180, "aspect_shift": 150}, "cluster": {"scale": 40, "strength": 0.5},
         "scale": [0.8, 1.3], "wind_scale": 0.8, "lod_bias": 0.5}]})");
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
    const json out = s::encode_components(r, e)["biome"];
    EXPECT_EQ(out["recipes"][0]["height"], json::array({400.0, 1800.0, 50.0}));
    EXPECT_TRUE(out["recipes"][0]["wear"].is_null());

    // A second entity decodes the encoding to the same component.
    const entt::entity e2 = r.create();
    ASSERT_OK(s::apply_component(r, e2, "biome", out, true));
    EXPECT_EQ(s::encode_components(r, e2)["biome"], out);

    for (const char* bad : {R"({"recipes": [{"density": 50}]})", R"({"recipes": [{"slope": [10, 5]}]})",
                            R"({"recipes": [{"height": [0, 1, -1]}]})", R"({"recipes": [{"aspect": {"facing": 999}}]})",
                            R"({"recipes": [{"nope": 1}]})", R"({"recipes": 3})"}) {
        const entt::entity x = r.create();
        EXPECT_FALSE(s::apply_component(r, x, "biome", json::parse(bad), true)) << bad;
    }
}

} // namespace
} // namespace quat::test
