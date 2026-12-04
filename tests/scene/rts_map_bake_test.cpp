// Gathering and baking the RTS map from a scene (ROADMAP G21.0b): terrain
// heights in centimetres, static box colliders as blockers, the navmesh's
// agreement, and the stale check.

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/nav/navmesh.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/rts_map_bake.hpp"
#include "engine/terrain/heightmap.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace engine;

// A 64 m tile centred on (32, 32) whose height is 10 m plus 0.1 m per metre
// of x.
terrain::Heightmap ramp_tile() {
    terrain::Heightmap map;
    map.resolution = 65;
    map.tile_size_m = 64.0F;
    map.heights.resize(65U * 65U);
    for (std::uint32_t z = 0; z < 65U; ++z) {
        for (std::uint32_t x = 0; x < 65U; ++x) map.heights[z * 65U + x] = 10.0F + 0.1F * static_cast<float>(x);
    }
    return map;
}

entt::entity add_box(entt::registry& r, glm::vec3 centre, glm::vec3 half, bool dynamic = false) {
    const entt::entity e = r.create();
    scene::Transform t;
    t.local = t.world = glm::translate(glm::mat4(1.0F), centre);
    r.emplace<scene::Transform>(e, t);
    scene::Collider c;
    c.half_extents = half;
    r.emplace<scene::Collider>(e, c);
    if (dynamic) {
        scene::RigidBody body;
        body.motion = scene::BodyMotion::dynamic;
        r.emplace<scene::RigidBody>(e, body);
    }
    return e;
}

} // namespace

TEST(RtsMapScene, TerrainBecomesCentimetreHeightsAndTheMapSizeFollowsTheTile) {
    entt::registry registry;
    const terrain::Heightmap map = ramp_tile();
    const scene::NavTerrainTile tile{&map, glm::vec3(32.0F, 5.0F, 32.0F)};
    auto src = scene::gather_rts_map_source(registry, std::span(&tile, 1), {});
    ASSERT_OK(src);
    EXPECT_EQ(src->width, 64U);
    EXPECT_EQ(src->height, 64U);
    EXPECT_EQ(src->origin.x.raw(), 0); // the tile's corner at x = 0
    // Cell (10, 3): centre x = 10.5 -> 5 (tile y) + 10 + 1.05 = 16.05 m.
    EXPECT_EQ(src->height_cm[3U * 64U + 10U], 1605);
    for (const std::uint8_t b : src->blocked) EXPECT_EQ(b, 0);
}

TEST(RtsMapScene, StaticBoxesBlockAndKerbsAndMoversDoNot) {
    entt::registry registry;
    scene::RtsMapBakeSettings settings;
    settings.origin = glm::vec2(0.0F);
    settings.width = settings.height = 40;
    add_box(registry, {10.0F, 1.0F, 10.0F}, {2.0F, 1.0F, 2.0F});          // a wall block: cells 8..11
    add_box(registry, {25.0F, 0.1F, 25.0F}, {2.0F, 0.1F, 2.0F});          // a kerb: below 0.5 m
    add_box(registry, {30.0F, 1.0F, 5.0F}, {2.0F, 1.0F, 2.0F}, true);     // a dynamic body
    add_box(registry, {5.0F, 6.0F, 30.0F}, {2.0F, 0.5F, 2.0F});           // a beam 5.5 m up
    auto src = scene::gather_rts_map_source(registry, {}, settings);
    ASSERT_OK(src);
    const auto blocked = [&](std::uint32_t x, std::uint32_t y) { return src->blocked[y * 40U + x] != 0U; };
    EXPECT_TRUE(blocked(9, 9));
    EXPECT_TRUE(blocked(11, 11));
    EXPECT_FALSE(blocked(12, 12));
    EXPECT_FALSE(blocked(25, 25));
    EXPECT_FALSE(blocked(30, 5));
    EXPECT_FALSE(blocked(5, 30));
    EXPECT_EQ(src->height_cm[0], 0); // no terrain: flat at y = 0
}

TEST(RtsMapScene, SceneWithoutTerrainNeedsASize) {
    entt::registry registry;
    EXPECT_FALSE(scene::gather_rts_map_source(registry, {}, {}));
    scene::RtsMapBakeSettings big;
    big.origin = glm::vec2(0.0F);
    big.width = big.height = 5000;
    EXPECT_FALSE(scene::gather_rts_map_source(registry, {}, big));
}

TEST(RtsMapScene, AHugeTileIsRefusedNotUndefined) {
    entt::registry registry;
    terrain::Heightmap map = ramp_tile();
    map.tile_size_m = 1.0e30F;
    const scene::NavTerrainTile tile{&map, glm::vec3(0.0F)};
    EXPECT_FALSE(scene::gather_rts_map_source(registry, std::span(&tile, 1), {}));
}

TEST(RtsMapScene, ABadTileSizeIsRefused) {
    entt::registry registry;
    for (const float size : {0.0F, -4.0F, std::numeric_limits<float>::quiet_NaN(), 1.0e9F}) {
        terrain::Heightmap map = ramp_tile();
        map.tile_size_m = size;
        const scene::NavTerrainTile tile{&map, glm::vec3(0.0F)};
        EXPECT_FALSE(scene::gather_rts_map_source(registry, std::span(&tile, 1), {})) << size;
    }
}

TEST(RtsMapScene, CellsOffTheTerrainAreBlocked) {
    entt::registry registry;
    const terrain::Heightmap map = ramp_tile();
    const scene::NavTerrainTile tile{&map, glm::vec3(32.0F, 0.0F, 32.0F)};
    scene::RtsMapBakeSettings settings;
    settings.origin = glm::vec2(-8.0F, 0.0F);
    settings.width = 72;
    settings.height = 64;
    auto src = scene::gather_rts_map_source(registry, std::span(&tile, 1), settings);
    ASSERT_OK(src);
    EXPECT_NE(src->blocked[5], 0);       // x = -2.5: off the tile
    EXPECT_EQ(src->blocked[8 + 5], 0);   // x = 5.5: on it
}

TEST(RtsMapScene, NavmeshAgreementBlocksWhereThereIsNoWalkableSurface) {
    entt::registry registry;
    // A navmesh over x in [0, 20] only, inside a 40 x 40 map.
    const std::vector<glm::vec3> verts = {{0, 0, 0}, {0, 0, 40}, {20, 0, 40}, {20, 0, 0}};
    const std::vector<std::uint32_t> idx = {0, 1, 2, 0, 2, 3};
    auto mesh = nav::NavMesh::build(verts, idx);
    ASSERT_OK(mesh);
    scene::RtsMapBakeSettings settings;
    settings.origin = glm::vec2(0.0F);
    settings.width = settings.height = 40;
    settings.navmesh = &*mesh;
    auto src = scene::gather_rts_map_source(registry, {}, settings);
    ASSERT_OK(src);
    EXPECT_EQ(src->blocked[20U * 40U + 10U], 0);
    EXPECT_NE(src->blocked[20U * 40U + 30U], 0);
}

TEST(RtsMapScene, BakeIsStaleWhenTheSceneChanges) {
    entt::registry registry;
    scene::RtsMapBakeSettings settings;
    settings.origin = glm::vec2(0.0F);
    settings.width = settings.height = 40;
    auto map = scene::bake_scene_rts_map(registry, {}, settings);
    ASSERT_OK(map);
    auto fresh = scene::gather_rts_map_source(registry, {}, settings);
    ASSERT_OK(fresh);
    EXPECT_FALSE(sim::rts_map_is_stale(*map, *fresh));
    add_box(registry, {10.0F, 1.0F, 10.0F}, {2.0F, 1.0F, 2.0F});
    auto changed = scene::gather_rts_map_source(registry, {}, settings);
    ASSERT_OK(changed);
    EXPECT_TRUE(sim::rts_map_is_stale(*map, *changed));
}

// The coarse blocker grid is an index, not a different rule: every cell
// decides as the all-blockers loop did (here written out, with boxes turned
// every which way, on a map several sectors wide and across its edges).
TEST(RtsMapScene, TheBlockerGridDecidesLikeTheBruteForceLoop) {
    entt::registry registry;
    struct Box {
        glm::mat4 world;
        glm::vec3 half;
    };
    std::vector<Box> boxes;
    std::uint32_t seed = 12345U;
    const auto next = [&seed] {
        seed = seed * 1664525U + 1013904223U;
        return static_cast<float>(seed >> 8U) / static_cast<float>(1U << 24U);
    };
    for (int i = 0; i < 120; ++i) {
        const glm::vec3 centre(-10.0F + next() * 150.0F, next() * 3.0F, -10.0F + next() * 130.0F);
        const glm::vec3 half(0.3F + next() * 6.0F, 0.2F + next() * 2.0F, 0.3F + next() * 6.0F);
        const entt::entity e = registry.create();
        scene::Transform t;
        t.local = t.world = glm::rotate(glm::translate(glm::mat4(1.0F), centre), next() * 6.2831853F,
                                        glm::normalize(glm::vec3(next() + 0.1F, next() + 0.1F, next() + 0.1F)));
        registry.emplace<scene::Transform>(e, t);
        scene::Collider c;
        c.half_extents = half;
        registry.emplace<scene::Collider>(e, c);
        boxes.push_back({t.world, half});
    }
    scene::RtsMapBakeSettings settings;
    settings.origin = glm::vec2(0.0F);
    settings.width = 100;
    settings.height = 90;
    auto src = scene::gather_rts_map_source(registry, {}, settings);
    ASSERT_OK(src);
    std::size_t blocked = 0;
    for (std::uint32_t y = 0; y < settings.height; ++y) {
        for (std::uint32_t x = 0; x < settings.width; ++x) {
            const float cx = static_cast<float>(x) + 0.5F;
            const float cz = static_cast<float>(y) + 0.5F;
            bool expect = false;
            for (const Box& b : boxes) {
                for (const float probe : {0.5F, 1.0F, 1.5F}) {
                    const glm::vec3 local = glm::vec3(glm::inverse(b.world) * glm::vec4(cx, probe, cz, 1.0F));
                    if (std::abs(local.x) <= b.half.x && std::abs(local.y) <= b.half.y && std::abs(local.z) <= b.half.z) {
                        expect = true;
                    }
                }
            }
            EXPECT_EQ(src->blocked[static_cast<std::size_t>(y) * settings.width + x] != 0U, expect)
                << "cell " << x << "," << y;
            blocked += expect ? 1U : 0U;
        }
    }
    EXPECT_GT(blocked, 200U) << "the boxes must cover a good part of the map for this to test anything";
    EXPECT_LT(blocked, static_cast<std::size_t>(settings.width) * settings.height * 9U / 10U);
}

// A cancelled gather says so, and a progress counter walks the sector rows.
TEST(RtsMapScene, AGatherReportsSectorRowsAndStopsWhenCancelled) {
    entt::registry registry;
    scene::RtsMapBakeSettings settings;
    settings.origin = glm::vec2(0.0F);
    settings.width = 70;
    settings.height = 70; // three sector rows
    const auto world = scene::snapshot_rts_map_world(registry, {}, nullptr);
    sim::RtsMapBakeProgress progress;
    auto src = scene::gather_rts_map_source(*world, settings, &progress);
    ASSERT_OK(src);
    EXPECT_EQ(progress.rows_total.load(), 3U);
    EXPECT_EQ(progress.rows_done.load(), 3U);
    auto map = sim::bake_rts_map(*src, &progress);
    ASSERT_OK(map);
    EXPECT_EQ(progress.phase.load(), sim::RtsMapBakeProgress::Phase::bake);
    EXPECT_EQ(progress.rows_done.load(), 3U);

    sim::RtsMapBakeProgress stopped;
    stopped.cancel.store(true);
    auto cancelled = scene::gather_rts_map_source(*world, settings, &stopped);
    ASSERT_FALSE(cancelled.has_value());
    EXPECT_EQ(cancelled.error().message, sim::k_rts_bake_cancelled);
    auto baked = sim::bake_rts_map(*src, &stopped);
    ASSERT_FALSE(baked.has_value());
    EXPECT_EQ(baked.error().message, sim::k_rts_bake_cancelled);
    // Cancelling changes no byte of an uncancelled bake.
    auto plain = sim::bake_rts_map(*src);
    ASSERT_OK(plain);
    EXPECT_EQ(sim::write_rts_map(*map), sim::write_rts_map(*plain));
}
