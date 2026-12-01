// The ocean surface mesh's LOD selection (R16.1): patches tile the water
// around the eye exactly once, neighbouring patches meet without cracks
// after the morph, and the selection is world-anchored and deterministic.

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/ocean_lod.hpp"

namespace {

namespace r = engine::renderer;

r::OceanLodView view_at(glm::dvec3 eye) {
    r::OceanLodView v;
    v.eye = eye;
    v.sea_level = 0.0F;
    v.wave_extent_m = 3.0F;
    return v;
}

// The patch covering eye-relative (x, z), and how many do.
int coverage(const std::vector<r::OceanPatch>& patches, glm::vec2 p) {
    int n = 0;
    for (const auto& q : patches) {
        const float size = q.cell * static_cast<float>(r::k_ocean_patch_quads);
        if (p.x >= q.corner_rel.x && p.x < q.corner_rel.x + size && p.y >= q.corner_rel.y &&
            p.y < q.corner_rel.y + size) {
            ++n;
        }
    }
    return n;
}

} // namespace

TEST(OceanLod, LevelsDoubleAndReachTheViewDistance) {
    r::OceanLodConfig c;
    const r::OceanLodLevels l = r::ocean_lod_levels(c);
    ASSERT_GT(l.count, 4U);
    EXPECT_GE(l.range(l.count - 1), c.view_distance_m);
    EXPECT_LT(l.range(l.count - 2), c.view_distance_m);
    EXPECT_FLOAT_EQ(l.range(3), 8.0F * l.range(0));
    EXPECT_FLOAT_EQ(l.cell(2), 4.0F * c.cell0_m);
    // A ratio below Strugar's minimum is raised to it.
    c.lod_ratio = 1.0F;
    EXPECT_FLOAT_EQ(r::ocean_lod_levels(c).range0_m,
                    r::ocean_min_lod_ratio(c.morph_start) * c.cell0_m * 32.0F);
}

TEST(OceanLod, PatchesTileTheWaterOnce) {
    r::OceanLodConfig c;
    c.view_distance_m = 3000.0F;
    const r::OceanLodLevels l = r::ocean_lod_levels(c);
    const r::OceanLodView v = view_at({1234.56, 12.0, -987.6});
    const auto patches = r::ocean_select(l, v);
    ASSERT_FALSE(patches.empty());
    for (int i = 0; i < 4000; ++i) {
        const float a = static_cast<float>(i) * 2.399963F; // golden angle spiral
        const float rad = 2800.0F * std::sqrt(static_cast<float>(i) / 4000.0F);
        const glm::vec2 p(rad * std::cos(a), rad * std::sin(a));
        EXPECT_EQ(coverage(patches, p), 1) << "at " << p.x << ", " << p.y;
    }
    // Level-0 patches belong to nodes within the level-0 range of the eye.
    for (const auto& q : patches) {
        if (q.level != 0) continue;
        const float size = q.cell * static_cast<float>(r::k_ocean_patch_quads);
        const glm::vec2 nearest = glm::max(glm::max(q.corner_rel, -(q.corner_rel + size)), glm::vec2(0.0F));
        EXPECT_LT(glm::length(nearest), l.range(0) + l.node(0) + v.wave_extent_m);
    }
}

TEST(OceanLod, NeighboursMeetWithoutCracks) {
    // Every morphed vertex on a patch's border coincides with a morphed
    // border vertex of the patch across that border.
    r::OceanLodConfig c;
    c.view_distance_m = 600.0F;
    const r::OceanLodLevels l = r::ocean_lod_levels(c);
    const r::OceanLodView v = view_at({17.3, 4.0, -8.9});
    const auto patches = r::ocean_select(l, v);
    // Border vertices, keyed on a 1 mm lattice.
    const auto key = [](glm::vec2 x) {
        return std::pair(static_cast<long long>(std::llround(x.x * 1000.0F)),
                         static_cast<long long>(std::llround(x.y * 1000.0F)));
    };
    std::map<std::pair<long long, long long>, int> border;
    const std::uint32_t q = r::k_ocean_patch_quads;
    const auto each_border = [&](const r::OceanPatch& p, auto&& fn) {
        for (std::uint32_t i = 0; i <= q; ++i) {
            for (const glm::uvec2 g : {glm::uvec2(i, 0), glm::uvec2(i, q), glm::uvec2(0, i), glm::uvec2(q, i)}) {
                fn(r::ocean_vertex(l, v, p, g.x, g.y).xz_rel);
            }
        }
    };
    for (const auto& p : patches) each_border(p, [&](glm::vec2 x) { ++border[key(x)]; });
    int unmatched = 0;
    for (const auto& p : patches) {
        // Each border vertex is shared with the neighbour across (corners and
        // collapsed odd vertices count several times within one patch, so
        // count distinct patches).
        std::map<std::pair<long long, long long>, int> own;
        each_border(p, [&](glm::vec2 x) { ++own[key(x)]; });
        for (const auto& [k, n] : own) {
            const glm::vec2 x(static_cast<float>(k.first) * 1e-3F, static_cast<float>(k.second) * 1e-3F);
            if (glm::length(x) > 0.8F * c.view_distance_m) continue; // the outer rim
            if (border[k] <= n) ++unmatched;
        }
    }
    EXPECT_EQ(unmatched, 0);
}

TEST(OceanLod, SelectionIsWorldAnchored) {
    // Moving the eye by less than a cell moves every patch by exactly that
    // offset in eye-relative space: the world positions stay put.
    const r::OceanLodLevels l = r::ocean_lod_levels({});
    const auto a = r::ocean_select(l, view_at({100.0, 5.0, 200.0}));
    const auto b = r::ocean_select(l, view_at({100.05, 5.0, 200.05}));
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_NEAR(a[i].corner_rel.x - b[i].corner_rel.x, 0.05F, 2e-3F);
        EXPECT_EQ(a[i].level, b[i].level);
    }
}

TEST(OceanLod, FrustumCullsPatchesBehindTheEye) {
    r::OceanLodConfig c;
    c.view_distance_m = 2000.0F;
    const r::OceanLodLevels l = r::ocean_lod_levels(c);
    r::OceanLodView v = view_at({0.0, 10.0, 0.0});
    const auto all = r::ocean_select(l, v);
    v.frustum[0] = glm::vec4(0.0F, 0.0F, 1.0F, 0.0F); // keep z >= 0 only
    const auto front = r::ocean_select(l, v);
    EXPECT_LT(front.size(), all.size() * 3 / 4);
    for (const auto& p : front) {
        EXPECT_GE(p.corner_rel.y + p.cell * static_cast<float>(r::k_ocean_patch_quads) + v.wave_extent_m, 0.0F);
    }
}
