// R15.2 (#344): the toroidal voxel scene's bookkeeping (voxel_regions.hpp):
// a scroll rebuilds exactly the voxels that entered, as disjoint slabs; the
// storage of a voxel that stays does not move; a record of what changed is
// independent of where the volume stands.

#include <cstdint>
#include <fstream>
#include <iterator>
#include <random>
#include <regex>
#include <string>
#include <set>
#include <span>
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/voxel_regions.hpp"
#include "renderer/voxel_tracer_impl.hpp"

namespace {

namespace r = engine::renderer;

r::VoxelVolume volume(const glm::ivec3& base, const glm::ivec3& dims = {6, 4, 5}) {
    r::VoxelVolume v;
    v.dims = dims;
    v.voxel_size = 0.5F;
    v.base = base;
    return v;
}

bool contains(const r::VoxelRegion& reg, const glm::ivec3& p) {
    return glm::all(glm::lessThanEqual(reg.lo, p)) && glm::all(glm::lessThanEqual(p, reg.hi));
}

// #501: the GPU's clip boxes are indexed by position, so the list the
// dispatches use must hold no empty box and fit the constants' slots.
TEST(VoxelRegions, ClipBoxesAreCompactedOnceForTheCpuAndTheGpu) {
    const r::VoxelVolume v = volume({0, 0, 0});
    const r::VoxelRegion a{{0, 0, 0}, {1, 1, 1}};
    const r::VoxelRegion b{{3, 0, 0}, {5, 3, 4}};
    const r::VoxelRegion none; // empty
    const std::vector<r::VoxelRegion> kept = r::clip_boxes({none, a, none, b}, v);
    ASSERT_EQ(kept.size(), 2U);
    EXPECT_EQ(kept[0].lo, a.lo);
    EXPECT_EQ(kept[1].hi, b.hi);
    // What make_gpu_voxel_scene writes, slot by slot, is exactly this list.
    const r::GpuVoxelScene gpu = r::make_gpu_voxel_scene(v, glm::vec3(0.0F), kept, 0);
    ASSERT_EQ(gpu.clips.x, 2);
    EXPECT_EQ(glm::ivec3(gpu.clip_lo[1]), b.lo);
    EXPECT_EQ(glm::ivec3(gpu.clip_hi[1]), b.hi);
    // More boxes than slots: the whole volume, one box.
    std::vector<r::VoxelRegion> many(static_cast<std::size_t>(r::k_voxel_clip_slots) + 1, a);
    const std::vector<r::VoxelRegion> all = r::clip_boxes(many, v);
    ASSERT_EQ(all.size(), 1U);
    EXPECT_EQ(all[0].lo, glm::ivec3(0));
    EXPECT_EQ(all[0].hi, v.dims - 1);
    // Exactly the slots is kept as is, and nothing at all stays nothing.
    EXPECT_EQ(r::clip_boxes(std::vector<r::VoxelRegion>(static_cast<std::size_t>(r::k_voxel_clip_slots), a), v)
                  .size(),
              static_cast<std::size_t>(r::k_voxel_clip_slots));
    EXPECT_TRUE(r::clip_boxes({none}, v).empty());
}

TEST(VoxelRegions, ScrollSlabsHoldExactlyTheVoxelsThatEntered) {
    // Every shift up to one volume and a little more along each axis, in
    // both directions, checked voxel by voxel against the definition.
    const glm::ivec3 dims{6, 4, 5};
    const r::VoxelVolume before = volume({-3, 7, 2}, dims);
    int scrolled = 0;
    for (int dz = -6; dz <= 6; ++dz) {
        for (int dy = -5; dy <= 5; ++dy) {
            for (int dx = -7; dx <= 7; ++dx) {
                const glm::ivec3 shift{dx, dy, dz};
                const r::VoxelVolume now = volume(before.base + shift, dims);
                const std::vector<r::VoxelRegion> slabs = r::scroll_slabs(before, now);
                const bool apart = glm::any(glm::greaterThanEqual(glm::abs(shift), dims));
                if (apart) {
                    ASSERT_EQ(slabs.size(), 1U);
                    EXPECT_EQ(slabs[0].lo, glm::ivec3(0));
                    EXPECT_EQ(slabs[0].hi, dims - 1);
                    continue;
                }
                // One slab per axis it moved along.
                const auto axes = static_cast<std::size_t>((dx != 0) + (dy != 0) + (dz != 0));
                ASSERT_EQ(slabs.size(), axes);
                for (int z = 0; z < dims.z; ++z) {
                    for (int y = 0; y < dims.y; ++y) {
                        for (int x = 0; x < dims.x; ++x) {
                            const glm::ivec3 p{x, y, z};
                            const glm::ivec3 old = p + shift; // the same voxel in `before`
                            const bool held = glm::all(glm::greaterThanEqual(old, glm::ivec3(0))) &&
                                              glm::all(glm::lessThan(old, dims));
                            int in = 0;
                            for (const r::VoxelRegion& s : slabs) in += contains(s, p) ? 1 : 0;
                            ASSERT_EQ(in, held ? 0 : 1)
                                << "shift " << dx << "," << dy << "," << dz << " voxel " << x
                                << "," << y << "," << z;
                        }
                    }
                }
                scrolled += axes > 0 ? 1 : 0;
            }
        }
    }
    // Every non-zero shift smaller than the volume on all axes:
    // (2*5+1)(2*3+1)(2*4+1) - 1.
    EXPECT_EQ(scrolled, 11 * 7 * 9 - 1);
}

TEST(VoxelRegions, ASizeChangeRebuildsTheWholeVolume) {
    const r::VoxelVolume before = volume({0, 0, 0});
    r::VoxelVolume bigger = volume({1, 0, 0}, {8, 4, 5});
    ASSERT_EQ(r::scroll_slabs(before, bigger).size(), 1U);
    EXPECT_EQ(r::scroll_slabs(before, bigger)[0].hi, bigger.dims - 1);
    r::VoxelVolume finer = volume({1, 0, 0});
    finer.voxel_size = 0.25F;
    ASSERT_EQ(r::scroll_slabs(before, finer).size(), 1U);
    EXPECT_TRUE(r::scroll_slabs(before, before).empty());
}

TEST(VoxelRegions, AVoxelKeepsItsStorageWhileTheVolumeScrolls) {
    const glm::ivec3 dims{6, 4, 5};
    const r::VoxelVolume before = volume({-13, -2, 40}, dims);
    const glm::ivec3 shift{2, -1, -3};
    const r::VoxelVolume now = volume(before.base + shift, dims);
    std::set<std::tuple<int, int, int>> texels;
    for (int z = 0; z < dims.z; ++z) {
        for (int y = 0; y < dims.y; ++y) {
            for (int x = 0; x < dims.x; ++x) {
                const glm::ivec3 p{x, y, z};
                const glm::ivec3 t = r::voxel_storage(now, p);
                ASSERT_TRUE(glm::all(glm::greaterThanEqual(t, glm::ivec3(0))) &&
                            glm::all(glm::lessThan(t, dims)));
                texels.insert({t.x, t.y, t.z});
                const glm::ivec3 old = p + shift;
                if (glm::all(glm::greaterThanEqual(old, glm::ivec3(0))) &&
                    glm::all(glm::lessThan(old, dims))) {
                    EXPECT_EQ(t, r::voxel_storage(before, old));
                }
            }
        }
    }
    // A bijection onto the images.
    EXPECT_EQ(texels.size(), static_cast<std::size_t>(dims.x * dims.y * dims.z));
}

// A box beyond the volume touches it only through its margin: one that
// misses it by more than the margin is empty, however far (a placement
// leaving the gathered set far from a finer level touches none of it).
TEST(VoxelRegions, ABoxBeyondTheMarginMissesTheVolume) {
    const r::VoxelVolume v = volume({0, 0, 0}, {8, 8, 8}); // 4 m, voxels 0.5 m
    EXPECT_TRUE(r::voxel_box_of(v, {5.2F, 1.0F, 1.0F}, {6.0F, 2.0F, 2.0F}, 1).empty());
    EXPECT_TRUE(r::voxel_box_of(v, {500.0F, 1.0F, 1.0F}, {600.0F, 2.0F, 2.0F}, 1).empty());
    EXPECT_TRUE(r::voxel_box_of(v, {-9.0F, 1.0F, 1.0F}, {-0.6F, 2.0F, 2.0F}, 1).empty());
    // Within the margin (the voxel just beyond the face): the face layer.
    const r::VoxelBox near = r::voxel_box_of(v, {4.1F, 1.0F, 1.0F}, {4.4F, 2.0F, 2.0F}, 1);
    EXPECT_EQ(near.lo, glm::ivec3(7, 1, 1));
    EXPECT_EQ(near.hi, glm::ivec3(7, 5, 5));
    // A huge box still covers the volume.
    const r::VoxelBox all = r::voxel_box_of(v, glm::vec3(-1e9F), glm::vec3(1e9F), 1);
    EXPECT_EQ(all.lo, glm::ivec3(0));
    EXPECT_EQ(all.hi, glm::ivec3(7));
}

TEST(VoxelRegions, AVoxelInSeveralClipBoxesBelongsToTheFirst) {
    const std::vector<r::VoxelRegion> clips{{{0, 0, 0}, {1, 3, 4}}, {{1, 0, 0}, {5, 0, 4}}};
    EXPECT_EQ(r::voxel_clip_owner(clips, {1, 0, 2}), 0);
    EXPECT_EQ(r::voxel_clip_owner(clips, {2, 0, 2}), 1);
    EXPECT_EQ(r::voxel_clip_owner(clips, {2, 1, 2}), -1);
}

TEST(VoxelRegions, RecordsAreIndependentOfThePlacement) {
    // The same world box seen from two placements of the volume that both
    // hold it is the same absolute box, so a scroll alone changes nothing.
    const r::VoxelVolume a = volume({-10, -2, -10}, {40, 20, 40});
    const r::VoxelVolume b = volume({-7, -3, -12}, {40, 20, 40});
    const glm::vec3 lo{-1.2F, 0.0F, -0.4F};
    const glm::vec3 hi{0.9F, 2.1F, 1.7F};
    EXPECT_EQ(r::voxel_box_of(a, lo, hi, 1), r::voxel_box_of(b, lo, hi, 1));
    // In each volume's indices it is the same voxels.
    const r::VoxelRegion ra = r::region_in(a, r::voxel_box_of(a, lo, hi, 1));
    const r::VoxelRegion rb = r::region_in(b, r::voxel_box_of(a, lo, hi, 1));
    EXPECT_EQ(ra.lo + a.base, rb.lo + b.base);
    EXPECT_EQ(ra.hi + a.base, rb.hi + b.base);
}

// The C++ mirrors of lib/gi_voxels.slang's layout constants (#441 item 11:
// they were kept equal by hand).
int shader_int_constant(const std::string& name) {
    std::ifstream f(std::string(QUAT_SHADER_SOURCE_DIR) + "/lib/gi_voxels.slang");
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::regex decl("static const (?:u?int) " + name + R"(\s*=\s*([0-9]+)\s*;)");
    std::smatch m;
    return std::regex_search(text, m, decl) ? std::stoi(m[1].str()) : -1;
}

TEST(VoxelRegions, ShaderLayoutConstantsMatchTheirCppMirrors) {
    EXPECT_EQ(shader_int_constant("VOXEL_ACCUM_STRIDE"),
              static_cast<int>(engine::renderer::gi_voxel_accum_words));
    EXPECT_EQ(shader_int_constant("VOXEL_MAX_CLIPS"), r::k_voxel_clip_slots);
    EXPECT_EQ(shader_int_constant("VOXEL_MAX_LEVELS"), r::k_max_cascades);
}

} // namespace

namespace {

// #670: the dirty-region budget. A changed box over the budget is rebuilt in
// slabs over several frames: none is over the budget, together they cover the
// box exactly once, and a box within the budget is rebuilt at once.
TEST(VoxelRegions, DirtyBudgetSplitsABigBoxIntoDisjointSlabs) {
    const r::VoxelBox small{{2, 3, 4}, {9, 8, 7}};
    const r::VoxelBudgetSplit whole = r::split_voxel_budget(small, 1000);
    EXPECT_EQ(whole.now, small);
    EXPECT_TRUE(whole.later.empty());
    EXPECT_TRUE(r::split_voxel_budget({}, 1000).now.empty());

    const auto count = [](const r::VoxelBox& b) {
        return b.empty() ? std::int64_t{0}
                         : static_cast<std::int64_t>(b.hi.x - b.lo.x + 1) * (b.hi.y - b.lo.y + 1) *
                               (b.hi.z - b.lo.z + 1);
    };
    const r::VoxelBox big{{-20, 0, 5}, {99, 39, 64}};
    for (const std::int64_t budget : {std::int64_t{1}, std::int64_t{700}, std::int64_t{5000},
                                      std::int64_t{100000}}) {
        r::VoxelBox pending = big;
        std::int64_t total = 0;
        int frames = 0;
        while (!pending.empty()) {
            const r::VoxelBudgetSplit s = r::split_voxel_budget(pending, budget);
            ASSERT_FALSE(s.now.empty());
            // A slab is at least one voxel thick: a budget under one row still
            // makes progress.
            const glm::ivec3 size = pending.hi - pending.lo + 1;
            const std::int64_t row = count(pending) / std::max({size.x, size.y, size.z});
            EXPECT_LE(count(s.now), std::max(budget, row)) << "budget " << budget;
            total += count(s.now);
            pending = s.later;
            ASSERT_LT(++frames, 100000);
        }
        EXPECT_EQ(total, count(big)) << "budget " << budget;
    }
}

} // namespace
