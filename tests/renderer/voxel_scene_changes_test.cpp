// R15.2 (#491): what changed in the GI voxel scene between frames
// (voxel_scene_changes.hpp): a draw whose instances did not change is
// skipped whole, without looking at its instances; a draw that changed is
// diffed instance by instance as a multiset, so only the placements that
// moved, entered or left report their boxes; skinned draws always change;
// terrain tiles by placement and content. Then, per level, the voxels of
// those boxes outside the scroll slabs. Device-free: CPU-side meshes.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/voxel_regions.hpp"
#include "renderer/voxel_scene_changes.hpp"

namespace {

namespace r = engine::renderer;
namespace d = engine::renderer::detail;
namespace a = engine::asset;

// A unit cube mesh (bounds only) and a material.
struct Assets {
    a::MeshAsset     cube;
    a::MeshAsset     other;
    a::MaterialAsset stone;
    Assets() {
        cube.bounds = {glm::vec3(-0.5F), glm::vec3(0.5F)};
        other.bounds = {glm::vec3(-1.0F), glm::vec3(1.0F)};
    }
};

glm::mat4 at(const glm::vec3& p) { return glm::translate(glm::mat4(1.0F), p); }

// One draw of `mesh` with an instance at each of `positions`.
void add_draw(r::InstancedDrawList& list, const a::MeshAsset& mesh, const a::MaterialAsset& mat,
              std::span<const glm::vec3> positions) {
    r::InstancedDraw draw;
    draw.mesh = &mesh;
    draw.material = &mat;
    draw.first_instance = static_cast<std::uint32_t>(list.instances.size());
    draw.instance_count = static_cast<std::uint32_t>(positions.size());
    for (const glm::vec3& p : positions) list.instances.push_back(r::make_instance_data(at(p)));
    list.draws.push_back(draw);
}

std::vector<glm::vec3> row(int n, float y = 0.0F) {
    std::vector<glm::vec3> out;
    for (int i = 0; i < n; ++i) out.emplace_back(2.0F * static_cast<float>(i), y, 0.0F);
    return out;
}

// The union of `boxes` (and how many there are).
d::WorldBox hull(std::span<const d::WorldBox> boxes) {
    d::WorldBox h;
    for (const d::WorldBox& b : boxes) {
        h.lo = glm::min(h.lo, b.lo);
        h.hi = glm::max(h.hi, b.hi);
    }
    return h;
}

TEST(VoxelSceneChanges, AFrameLikeTheLastIsSkippedWithoutLookingAtItsInstances) {
    Assets as;
    r::InstancedDrawList list;
    add_draw(list, as.cube, as.stone, row(1000));
    add_draw(list, as.other, as.stone, row(10, 5.0F));
    d::SceneChanges changes;
    // The first frame reports everything.
    EXPECT_EQ(changes.update(&list, {}).size(), 1010U);
    EXPECT_EQ(changes.instances_diffed(), 1010U);
    // The same draws again: nothing, and no instance looked at (the early
    // out on the draws' hashes).
    EXPECT_TRUE(changes.update(&list, {}).empty());
    EXPECT_EQ(changes.instances_diffed(), 0U);
    EXPECT_EQ(changes.draws().size(), 2U);
}

TEST(VoxelSceneChanges, OnlyTheInstancesThatChangedReportTheirBoxes) {
    Assets as;
    std::vector<glm::vec3> placements = row(100);
    r::InstancedDrawList before;
    add_draw(before, as.cube, as.stone, placements);
    add_draw(before, as.other, as.stone, row(10, 5.0F));
    d::SceneChanges changes;
    (void)changes.update(&before, {});
    // One placement moves 3 m up: its old and new boxes, and only the
    // changed draw is diffed.
    placements[40].y += 3.0F;
    r::InstancedDrawList moved;
    add_draw(moved, as.cube, as.stone, placements);
    add_draw(moved, as.other, as.stone, row(10, 5.0F));
    const std::span<const d::WorldBox> changed = changes.update(&moved, {});
    ASSERT_EQ(changed.size(), 2U);
    const d::WorldBox h = hull(changed);
    EXPECT_EQ(h.lo, glm::vec3(79.5F, -0.5F, -0.5F));
    EXPECT_EQ(h.hi, glm::vec3(80.5F, 3.5F, 0.5F));
    EXPECT_EQ(changes.instances_diffed(), 100U);
    // The same placements in another order: nothing changed.
    std::vector<glm::vec3> shuffled = placements;
    std::mt19937 rng(491);
    std::shuffle(shuffled.begin(), shuffled.end(), rng);
    r::InstancedDrawList reordered;
    add_draw(reordered, as.cube, as.stone, shuffled);
    add_draw(reordered, as.other, as.stone, row(10, 5.0F));
    EXPECT_TRUE(changes.update(&reordered, {}).empty());
    // Gathered at the edge: the first leaves, one enters at the far end.
    std::vector<glm::vec3> gathered(shuffled.begin(), shuffled.end());
    gathered.erase(std::ranges::find(gathered, glm::vec3(0.0F)));
    gathered.emplace_back(300.0F, 0.0F, 0.0F);
    r::InstancedDrawList edge;
    add_draw(edge, as.cube, as.stone, gathered);
    add_draw(edge, as.other, as.stone, row(10, 5.0F));
    const std::span<const d::WorldBox> e = changes.update(&edge, {});
    ASSERT_EQ(e.size(), 2U);
    EXPECT_EQ(hull(e).lo.x, -0.5F);
    EXPECT_EQ(hull(e).hi.x, 300.5F);
    // Twins: two equal placements, one of which goes.
    std::vector<glm::vec3> twins = gathered;
    twins.push_back(twins.front());
    r::InstancedDrawList two;
    add_draw(two, as.cube, as.stone, twins);
    add_draw(two, as.other, as.stone, row(10, 5.0F));
    EXPECT_EQ(changes.update(&two, {}).size(), 1U);
    EXPECT_EQ(changes.update(&edge, {}).size(), 1U);
}

// A reordered list takes the multiset fallback; one placement gone from it
// reports exactly its box, wherever its hash sorts — the first, the last
// (left over after the merge: #491 re-review) or between. Every placement
// is removed in turn, so one of them is the one that sorts last.
TEST(VoxelSceneChanges, AReorderedListMissingOnePlacementReportsOnlyIt) {
    Assets as;
    const std::vector<glm::vec3> base = row(60);
    r::InstancedDrawList whole;
    add_draw(whole, as.cube, as.stone, base);
    std::mt19937 rng(20261203U);
    for (std::size_t gone = 0; gone < base.size(); ++gone) {
        d::SceneChanges changes;
        (void)changes.update(&whole, {});
        std::vector<glm::vec3> shuffled = base;
        shuffled.erase(shuffled.begin() + static_cast<std::ptrdiff_t>(gone));
        std::shuffle(shuffled.begin(), shuffled.end(), rng);
        r::InstancedDrawList frame;
        add_draw(frame, as.cube, as.stone, shuffled);
        const std::span<const d::WorldBox> changed = changes.update(&frame, {});
        ASSERT_EQ(changed.size(), 1U) << "placement " << gone;
        EXPECT_EQ(changed[0].lo, base[gone] - 0.5F) << "placement " << gone;
        EXPECT_EQ(changed[0].hi, base[gone] + 0.5F) << "placement " << gone;
    }
}

TEST(VoxelSceneChanges, RemovedDrawsAndSkinnedDraws) {
    Assets as;
    r::InstancedDrawList list;
    add_draw(list, as.cube, as.stone, row(3));
    add_draw(list, as.other, as.stone, row(2, 9.0F));
    d::SceneChanges changes;
    (void)changes.update(&list, {});
    // The second draw removed: its two instances' boxes.
    r::InstancedDrawList one;
    add_draw(one, as.cube, as.stone, row(3));
    const std::span<const d::WorldBox> removed = changes.update(&one, {});
    ASSERT_EQ(removed.size(), 2U);
    EXPECT_EQ(hull(removed).lo.y, 8.0F);
    // A skinned draw changes every frame: its grown bounds, old and new.
    r::InstancedDrawList skinned = one;
    add_draw(skinned, as.cube, as.stone, row(1, 20.0F));
    skinned.draws.back().skinned_vertices = reinterpret_cast<VkBuffer>(std::uintptr_t{0x1234});
    (void)changes.update(&skinned, {});
    const std::span<const d::WorldBox> again = changes.update(&skinned, {});
    ASSERT_EQ(again.size(), 2U);
    EXPECT_EQ(again[0].lo, glm::vec3(-1.0F, 19.0F, -1.0F)); // grown by half its extent
    EXPECT_EQ(changes.instances_diffed(), 0U);
}

TEST(VoxelSceneChanges, TerrainTilesByPlacementAndContent) {
    r::TerrainHeightTile t;
    t.view = reinterpret_cast<VkImageView>(std::uintptr_t{0x10});
    t.origin_xz = {0.0F, 0.0F};
    t.size_m = 16.0F;
    t.max_height = 3.0F;
    t.resolution = 16;
    d::SceneChanges changes;
    EXPECT_EQ(changes.update(nullptr, std::span(&t, 1)).size(), 1U);
    EXPECT_TRUE(changes.update(nullptr, std::span(&t, 1)).empty());
    // New content (a streamed-in replacement): old and new.
    r::TerrainHeightTile higher = t;
    higher.max_height = 5.0F;
    EXPECT_EQ(changes.update(nullptr, std::span(&higher, 1)).size(), 2U);
    EXPECT_EQ(changes.update(nullptr, {}).size(), 1U);
}

// #501 (from the #491 review): records were keyed by handle and pointer
// values, which the allocator reuses. A tile re-baked into a new image whose
// view has the old one's handle value, and a mesh or material re-created at
// the old one's address, are changes; moving an asset (its address changes,
// its content does not) is not.
TEST(VoxelSceneChanges, ARecreatedTileOrAssetAtAReusedHandleOrAddressIsAChange) {
    r::TerrainHeightTile t;
    t.view = reinterpret_cast<VkImageView>(std::uintptr_t{0x10});
    t.origin_xz = {0.0F, 0.0F};
    t.size_m = 16.0F;
    t.max_height = 3.0F;
    t.resolution = 16;
    t.revision = 7;
    d::SceneChanges tiles;
    EXPECT_EQ(tiles.update(nullptr, std::span(&t, 1)).size(), 1U);
    EXPECT_TRUE(tiles.update(nullptr, std::span(&t, 1)).empty());
    // Same view handle, same heights range, new content: old and new boxes.
    r::TerrainHeightTile rebaked = t;
    rebaked.revision = 8;
    EXPECT_EQ(tiles.update(nullptr, std::span(&rebaked, 1)).size(), 2U);

    Assets as;
    r::InstancedDrawList list;
    add_draw(list, as.cube, as.stone, row(3));
    d::SceneChanges changes;
    (void)changes.update(&list, {});
    EXPECT_TRUE(changes.update(&list, {}).empty());
    // The mesh re-created at the same address: every instance changes.
    const a::MeshAsset* before = &as.cube;
    as.cube = a::MeshAsset{};
    as.cube.bounds = {glm::vec3(-0.5F), glm::vec3(0.5F)};
    ASSERT_EQ(before, &as.cube);
    EXPECT_EQ(changes.update(&list, {}).size(), 6U) << "3 instances gone, 3 new";
    EXPECT_TRUE(changes.update(&list, {}).empty());
    // So is the material.
    as.stone = a::MaterialAsset{};
    EXPECT_EQ(changes.update(&list, {}).size(), 6U);
    // A copy of the draw list pointing at a moved asset (same generation) is not.
    a::MeshAsset moved = std::move(as.cube);
    r::InstancedDrawList relocated = list;
    relocated.draws[0].mesh = &moved;
    EXPECT_TRUE(changes.update(&relocated, {}).empty());
}

r::VoxelVolume volume(const glm::ivec3& base, const glm::ivec3& dims) {
    r::VoxelVolume v;
    v.dims = dims;
    v.voxel_size = 0.5F;
    v.base = base;
    return v;
}

// Boxes outside the volume, or inside the covered (scroll-slab) boxes, are
// left out; one straddling a slab's edge stays, clipped to the volume.
TEST(VoxelSceneChanges, ChangesInsideTheSlabsOrOutsideTheVolumeDirtyNothing) {
    const r::VoxelVolume v = volume({0, 0, 0}, {16, 8, 16}); // 8 x 4 x 8 m
    const std::vector<r::VoxelBox> slabs{{{12, 0, 0}, {15, 7, 15}}, {{0, 0, 13}, {11, 7, 15}}};
    const auto box = [](glm::vec3 lo, glm::vec3 hi) { return d::WorldBox{lo, hi}; };
    // In one slab (with its voxel of margin), across both, beyond the volume.
    const std::vector<d::WorldBox> in_slab{box({6.8F, 1.0F, 1.0F}, {7.2F, 1.2F, 1.2F})};
    EXPECT_TRUE(d::dirty_box(in_slab, v, slabs).empty());
    const std::vector<d::WorldBox> across{box({5.8F, 1.0F, 7.0F}, {6.6F, 1.2F, 7.2F})};
    EXPECT_TRUE(d::dirty_box(across, v, slabs).empty());
    const std::vector<d::WorldBox> beyond{box({-9.0F, 1.0F, 1.0F}, {-2.0F, 1.2F, 1.2F})};
    EXPECT_TRUE(d::dirty_box(beyond, v, slabs).empty());
    // Straddling the first slab's edge.
    const std::vector<d::WorldBox> straddling{box({5.2F, 1.0F, 1.0F}, {9.0F, 1.2F, 1.2F})};
    EXPECT_EQ(d::dirty_box(straddling, v, slabs), (r::VoxelBox{{9, 1, 1}, {15, 3, 3}}));
}

// Timings of one update() and the three levels' dirty boxes, for the #491
// record: run with --gtest_also_run_disabled_tests.
TEST(VoxelSceneChanges, DISABLED_Timings) {
    Assets as;
    for (const int n : {10000, 50000, 100000}) {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> u(-200.0F, 200.0F);
        std::vector<glm::vec3> placements;
        for (int i = 0; i < n; ++i) placements.emplace_back(u(rng), 0.0F, u(rng));
        r::InstancedDrawList list;
        add_draw(list, as.cube, as.stone, placements);
        // A scroll at the gathered edge: 20 leave, 20 enter.
        std::vector<glm::vec3> scrolled(placements.begin() + 20, placements.end());
        for (int i = 0; i < 20; ++i) scrolled.emplace_back(u(rng), 0.0F, 250.0F);
        r::InstancedDrawList edge;
        add_draw(edge, as.cube, as.stone, scrolled);
        std::array<r::VoxelVolume, 3> levels{volume({-36, -12, -36}, {72, 24, 72}),
                                             volume({-36, -12, -36}, {72, 24, 72}),
                                             volume({-36, -12, -36}, {72, 24, 72})};
        levels[1].voxel_size = 1.0F;
        levels[2].voxel_size = 2.0F;
        d::SceneChanges changes;
        (void)changes.update(&list, {});
        const auto time = [&](const r::InstancedDrawList& frame) {
            const auto t0 = std::chrono::steady_clock::now();
            const std::span<const d::WorldBox> changed = changes.update(&frame, {});
            r::VoxelBox sink;
            for (const r::VoxelVolume& v : levels) sink = r::box_union(sink, d::dirty_box(changed, v));
            const auto t1 = std::chrono::steady_clock::now();
            EXPECT_GE(sink.hi.x, sink.lo.x - 1);
            return std::chrono::duration<double, std::milli>(t1 - t0).count();
        };
        const double same = time(list);
        const double scroll = time(edge);
        const double back = time(list);
        std::printf("[ GI ] %6d placements: unchanged %.3f ms, edge scroll %.3f ms (and back %.3f ms)\n",
                    n, same, scroll, back);
    }
}

} // namespace
