// CDLOD selection and morphing (R27.2): deterministic selection, a gap- and
// overlap-free patch cover, neighbours at most one level apart, and crack-free
// morphing (no T-junctions) between levels and between near and far sources.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "cdlod_world.hpp"
#include "engine/terrain/cdlod.hpp"

namespace {

using namespace cdlod_test;
using engine::terrain::CdlodLevels;
using engine::terrain::CdlodNode;
using engine::terrain::CdlodPatch;
using engine::terrain::CdlodView;
using engine::terrain::cdlod_patch_quads;

[[nodiscard]] std::int32_t patch_size(const CdlodPatch& p) {
    return static_cast<std::int32_t>(cdlod_patch_quads) << p.level;
}

[[nodiscard]] CdlodView eye_at(glm::vec2 lattice, float height, float planet_radius = 0.0F) {
    CdlodView v;
    v.eye_lattice = lattice;
    v.eye_height = height;
    v.planet_radius_m = planet_radius;
    return v; // zero planes: no frustum culling
}

[[nodiscard]] std::vector<CdlodPatch> select(const CdlodLevels& levels, const CdlodView& view,
                                             const World& world) {
    std::vector<glm::ivec2> tiles;
    for (const auto& [c, t] : world.tiles) tiles.push_back(c);
    const std::vector<CdlodNode> roots = engine::terrain::cdlod_roots(levels, view, tiles);
    return engine::terrain::cdlod_select(levels, view, roots, world.composite);
}

TEST(TerrainCdlod, LevelsFollowTheTileLattice) {
    engine::terrain::CdlodConfig c;
    c.tile_size_m = 2000.0F;
    c.tile_resolution = 1025;
    c.view_distance_m = 40'000.0F;
    const CdlodLevels l = engine::terrain::cdlod_levels(c);
    EXPECT_EQ(l.tile_level, 5U);
    EXPECT_EQ(l.quads_per_tile, 1024);
    EXPECT_FLOAT_EQ(l.quad_m, 1.953125F);
    EXPECT_FLOAT_EQ(l.tile_texel_step, 1.0F);
    EXPECT_GE(l.range[l.top_level], 40'000.0F);
    EXPECT_LT(l.range[l.top_level - 1], 40'000.0F);
    for (std::uint32_t i = 1; i < engine::terrain::cdlod_max_levels; ++i) {
        EXPECT_FLOAT_EQ(l.range[i], 2.0F * l.range[i - 1]);
        EXPECT_GT(l.morph_start[i], l.range[i - 1]);
        EXPECT_LT(l.morph_start[i], l.range[i]);
    }
    // A ratio too small for single-level neighbours is raised to the minimum.
    c.lod_distance_ratio = 0.5F;
    const CdlodLevels tight = engine::terrain::cdlod_levels(c);
    EXPECT_FLOAT_EQ(tight.range[0], 32.0F * tight.quad_m *
                                        engine::terrain::cdlod_min_distance_ratio(c.morph_start));
}

TEST(TerrainCdlod, SelectionIsDeterministic) {
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 0.5F);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config());
    const CdlodView view = eye_at(glm::vec2(40.0F, 25.0F), 160.0F);
    const auto a = select(levels, view, world);
    const auto b = select(levels, view, world);
    ASSERT_FALSE(a.empty());
    EXPECT_EQ(a, b);
}

// Every point within the horizon is covered by exactly one patch.
TEST(TerrainCdlod, PatchesCoverTheViewWithoutOverlap) {
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config());
    const glm::vec2 eye(40.0F, 25.0F);
    const auto patches = select(levels, eye_at(eye, 150.0F), world);
    const float reach = 0.8F * levels.view_distance_m / levels.quad_m;
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(-reach, reach);
    for (int i = 0; i < 4000; ++i) {
        const glm::vec2 p = eye + glm::vec2(u(rng), u(rng));
        if (glm::length(p - eye) > reach) continue;
        int covering = 0;
        for (const CdlodPatch& c : patches) {
            const glm::vec2 lo(c.corner);
            const auto s = static_cast<float>(patch_size(c));
            covering += p.x >= lo.x && p.x < lo.x + s && p.y >= lo.y && p.y < lo.y + s ? 1 : 0;
        }
        ASSERT_EQ(covering, 1) << "point " << p.x << "," << p.y;
    }
}

TEST(TerrainCdlod, BoundedWorldDrawsOnlyItsTiles) {
    const World world(glm::ivec2(0, 0), glm::ivec2(0, 0), 1, 1.0F, /*with_far=*/false);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config(/*far_field=*/false));
    const auto patches = select(levels, eye_at(glm::vec2(10.0F, 10.0F), 200.0F), world);
    std::int64_t area = 0;
    for (const CdlodPatch& p : patches) {
        EXPECT_TRUE(p.near);
        EXPECT_LE(p.level, levels.tile_level);
        area += static_cast<std::int64_t>(patch_size(p)) * patch_size(p);
    }
    EXPECT_EQ(area, 9LL * k_q * k_q); // the 3x3 tiles, once each
}

// For each pair of patches sharing an edge, both sides' morphed edge
// polylines (positions and heights) must agree: no cracks, no T-junctions.
void expect_crack_free(const CdlodLevels& levels, const CdlodView& view, const World& world) {
    const auto patches = select(levels, view, world);
    ASSERT_FALSE(patches.empty());
    struct Edge {
        std::int32_t fixed;      // the line (x for vertical edges, z for horizontal)
        std::int32_t lo, hi;     // span along the line
        bool         vertical;   // x = fixed
        std::vector<glm::vec2> poly; // (coordinate along the line, height)
        std::uint32_t level;
    };
    std::vector<Edge> edges;
    const auto n = cdlod_patch_quads;
    for (const CdlodPatch& p : patches) {
        const std::int32_t s = patch_size(p);
        for (int side = 0; side < 4; ++side) {
            Edge e;
            e.vertical = side < 2;
            e.level = p.level;
            e.fixed = e.vertical ? p.corner.x + (side == 1 ? s : 0) : p.corner.y + (side == 3 ? s : 0);
            e.lo = e.vertical ? p.corner.y : p.corner.x;
            e.hi = e.lo + s;
            for (std::uint32_t t = 0; t <= n; ++t) {
                const std::uint32_t gx = e.vertical ? (side == 1 ? n : 0) : t;
                const std::uint32_t gz = e.vertical ? t : (side == 3 ? n : 0);
                const auto v = engine::terrain::cdlod_vertex(levels, view, world.composite, p, gx, gz);
                const float along = e.vertical ? v.lattice.y : v.lattice.x;
                const float across = e.vertical ? v.lattice.x : v.lattice.y;
                ASSERT_EQ(across, static_cast<float>(e.fixed)) << "edge vertex left its edge";
                e.poly.emplace_back(along, v.height);
            }
            edges.push_back(std::move(e));
        }
    }
    const auto eval = [](const std::vector<glm::vec2>& poly, float s) {
        for (std::size_t i = 0; i + 1 < poly.size(); ++i) {
            if (s >= poly[i].x && s <= poly[i + 1].x) {
                const float len = poly[i + 1].x - poly[i].x;
                if (len <= 0.0F) return poly[i].y;
                return poly[i].y + (s - poly[i].x) / len * (poly[i + 1].y - poly[i].y);
            }
        }
        return poly.back().y;
    };
    int shared = 0;
    for (std::size_t i = 0; i < edges.size(); ++i) {
        for (std::size_t j = i + 1; j < edges.size(); ++j) {
            const Edge& a = edges[i];
            const Edge& b = edges[j];
            if (a.vertical != b.vertical || a.fixed != b.fixed) continue;
            const std::int32_t lo = std::max(a.lo, b.lo);
            const std::int32_t hi = std::min(a.hi, b.hi);
            if (hi <= lo) continue;
            ++shared;
            EXPECT_LE(a.level > b.level ? a.level - b.level : b.level - a.level, 1U)
                << "neighbours two levels apart";
            for (const auto* poly : {&a.poly, &b.poly}) {
                for (const glm::vec2& v : *poly) {
                    if (v.x < static_cast<float>(lo) || v.x > static_cast<float>(hi)) continue;
                    const float ha = eval(a.poly, v.x);
                    const float hb = eval(b.poly, v.x);
                    ASSERT_NEAR(ha, hb, 1e-3F)
                        << "crack on line " << a.fixed << (a.vertical ? " (x)" : " (z)") << " at "
                        << v.x << ", levels " << a.level << "/" << b.level;
                }
            }
        }
    }
    EXPECT_GT(shared, 0);
}

TEST(TerrainCdlod, MorphIsCrackFreeAcrossLevelsAndSources) {
    // Outer tiles half faded in: the near/far blend runs through the window.
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 0.4F);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config());
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> xz(-120.0F, 180.0F);
    std::uniform_real_distribution<float> up(2.0F, 600.0F);
    for (int i = 0; i < 6; ++i) {
        const glm::vec2 eye(xz(rng), xz(rng));
        const float h = world.composite.height(eye) + up(rng);
        SCOPED_TRACE(testing::Message() << "eye " << eye.x << "," << eye.y << " h " << h);
        expect_crack_free(levels, eye_at(eye, h), world);
    }
}

TEST(TerrainCdlod, MorphIsCrackFreeFromAltitude) {
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config());
    expect_crack_free(levels, eye_at(glm::vec2(30.0F, 20.0F), 2'500.0F), world);
}

// Curvature: a point d metres out sits d² / 2R below the eye's tangent plane
// (to first order), and none of it within the flat near range.
TEST(TerrainCdlod, CurvatureDropsFarPointsByDSquaredOverTwoR) {
    const float r = engine::terrain::cdlod_planet_radius_m;
    EXPECT_EQ(engine::terrain::cdlod_curvature_drop(500.0F, r), 0.0F);
    EXPECT_EQ(engine::terrain::cdlod_curvature_drop(30'000.0F, 0.0F), 0.0F);
    for (const float d : {5'000.0F, 10'000.0F, 40'000.0F, 120'000.0F}) {
        const float expected = d * d / (2.0F * r);
        EXPECT_NEAR(engine::terrain::cdlod_curvature_drop(d, r), expected, 2e-3F * expected) << d;
    }
    // The drawn vertex is the flat one lowered by exactly that drop.
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config());
    const engine::terrain::CdlodPatch patch{glm::ivec2(2560, 0), 4, false}; // 5 km out
    const auto flat = engine::terrain::cdlod_vertex(levels, eye_at(glm::vec2(0.0F), 500.0F),
                                                    world.composite, patch, 0, 0);
    const auto round = engine::terrain::cdlod_vertex(
        levels, eye_at(glm::vec2(0.0F), 500.0F, r), world.composite, patch, 0, 0);
    const float d = glm::length(flat.lattice) * k_quad_m;
    EXPECT_NEAR(flat.height - round.height, d * d / (2.0F * r), 1e-2F);
}

TEST(TerrainCdlod, MorphIsCrackFreeOnACurvedWorld) {
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 0.5F);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config());
    // A small planet exaggerates the drop (tens of metres inside the view).
    expect_crack_free(levels, eye_at(glm::vec2(30.0F, 20.0F), 300.0F, 200'000.0F), world);
    expect_crack_free(levels, eye_at(glm::vec2(30.0F, 20.0F), 300.0F,
                                     engine::terrain::cdlod_planet_radius_m),
                      world);
}

TEST(TerrainCdlod, FrustumCullingKeepsOnlyVisiblePatches) {
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    const CdlodLevels levels = engine::terrain::cdlod_levels(config());
    CdlodView view = eye_at(glm::vec2(32.0F, 32.0F), 300.0F);
    // Looking down +x, 60° vertical fov, eye-relative.
    const glm::mat4 v = glm::lookAt(glm::vec3(0.0F), glm::vec3(1.0F, -0.2F, 0.0F),
                                    glm::vec3(0.0F, 1.0F, 0.0F));
    const glm::mat4 p = glm::perspective(glm::radians(60.0F), 16.0F / 9.0F, 0.5F, 5000.0F);
    view.planes = engine::terrain::cdlod_frustum_planes(p * v);
    const auto culled = select(levels, view, world);
    const auto all = select(levels, eye_at(view.eye_lattice, view.eye_height), world);
    ASSERT_FALSE(culled.empty());
    EXPECT_LT(culled.size(), all.size() / 2);
    for (const CdlodPatch& c : culled) {
        // Nothing far behind the eye survives.
        const float far_x = static_cast<float>(c.corner.x + patch_size(c));
        EXPECT_GT(far_x, view.eye_lattice.x - 1.0F);
    }
}

} // namespace
