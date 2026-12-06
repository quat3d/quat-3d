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
int shader_int_constant(const std::string& name, const std::string& file = "lib/gi_voxels.slang") {
    std::ifstream f(std::string(QUAT_SHADER_SOURCE_DIR) + "/" + file);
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

// #670: the visibility blend stages every ray of a probe in groupshared
// memory, so its capacity must hold the fixed rays plus the largest
// rays_per_probe setting (the shader clamps silently otherwise).
TEST(VoxelRegions, TheBlendsRayStageHoldsEveryRayCount) {
    EXPECT_EQ(shader_int_constant("PROBE_FIXED_RAYS", "lib/probe_volume.slang"),
              static_cast<int>(engine::renderer::gi_fixed_rays));
    EXPECT_EQ(shader_int_constant("RAY_STAGE_MAX", "gi_probe_blend.slang"),
              static_cast<int>(engine::renderer::gi_fixed_rays) + r::GiSettings::k_rays.max);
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

// ---- #670: the carry-over of changed voxels (voxel_level_boxes) ---------------

std::int64_t voxels_of(const r::VoxelBox& b) {
    if (b.empty()) return 0;
    const glm::ivec3 n = b.hi - b.lo + 1;
    return static_cast<std::int64_t>(n.x) * n.y * n.z;
}

bool boxes_overlap(const r::VoxelBox& a, const r::VoxelBox& b) {
    return !a.empty() && !b.empty() && glm::all(glm::lessThanEqual(a.lo, b.hi)) &&
           glm::all(glm::lessThanEqual(b.lo, a.hi));
}

TEST(VoxelCarryOver, BoxSubtractGivesDisjointPiecesOfExactlyTheRest) {
    std::mt19937 rng(7);
    const auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    const auto box = [&] {
        const glm::ivec3 a(rnd(0, 9), rnd(0, 9), rnd(0, 9));
        return r::VoxelBox{a, a + glm::ivec3(rnd(0, 6), rnd(0, 6), rnd(0, 6))};
    };
    for (int i = 0; i < 500; ++i) {
        const r::VoxelBox b = box();
        const r::VoxelBox cut = box();
        const std::vector<r::VoxelBox> pieces = r::box_subtract(b, cut);
        std::int64_t total = 0;
        for (std::size_t p = 0; p < pieces.size(); ++p) {
            total += voxels_of(pieces[p]);
            EXPECT_FALSE(boxes_overlap(pieces[p], cut));
            EXPECT_TRUE(glm::all(glm::greaterThanEqual(pieces[p].lo, b.lo)) &&
                        glm::all(glm::lessThanEqual(pieces[p].hi, b.hi)));
            for (std::size_t q = p + 1; q < pieces.size(); ++q) {
                EXPECT_FALSE(boxes_overlap(pieces[p], pieces[q]));
            }
        }
        const r::VoxelBox inter{glm::max(b.lo, cut.lo), glm::min(b.hi, cut.hi)};
        EXPECT_EQ(total, voxels_of(b) - voxels_of(inter));
    }
}

// A volume of 16 x 8 x 16 voxels at the origin (2048 voxels), rebuilt through
// voxel_level_boxes with a budget of 64 voxels a frame, with a record of
// when each voxel changed and when it was rebuilt.
struct CarryOver {
    static constexpr std::int64_t k_budget = 64;
    r::VoxelVolume volume = [] {
        r::VoxelVolume v;
        v.dims = {16, 8, 16};
        v.voxel_size = 1.0F;
        v.base = {0, 0, 0};
        return v;
    }();
    r::VoxelLevelState state;
    std::vector<int> waiting = std::vector<int>(2048, -1); // frame it changed; -1: rebuilt
    std::vector<int> rebuilt = std::vector<int>(2048, 0);  // times rebuilt
    int frame = 0;
    int worst_wait = 0;
    bool rebuilt_unchanged = false; // a voxel was rebuilt that was not waiting

    [[nodiscard]] std::size_t index(const glm::ivec3& p) const {
        return static_cast<std::size_t>((p.z * volume.dims.y + p.y) * volume.dims.x + p.x);
    }
    [[nodiscard]] std::vector<r::VoxelRegion> step(const r::VoxelBox& changed,
                                                   std::uint64_t signature = 1) {
        const r::VoxelBox at{glm::max(changed.lo, volume.base),
                             glm::min(changed.hi, volume.base + volume.dims - 1)};
        for (int z = at.lo.z; !at.empty() && z <= at.hi.z; ++z) {
            for (int y = at.lo.y; y <= at.hi.y; ++y) {
                for (int x = at.lo.x; x <= at.hi.x; ++x) {
                    int& w = waiting[index({x, y, z})];
                    if (w < 0) w = frame;
                }
            }
        }
        auto boxes = r::voxel_level_boxes(
            state, volume, signature,
            [&](std::span<const r::VoxelBox>) { return changed; }, k_budget);
        for (const r::VoxelRegion& b : boxes) {
            for (int z = b.lo.z; !b.empty() && z <= b.hi.z; ++z) {
                for (int y = b.lo.y; y <= b.hi.y; ++y) {
                    for (int x = b.lo.x; x <= b.hi.x; ++x) {
                        const auto i = index({x, y, z});
                        ++rebuilt[i];
                        rebuilt_unchanged = rebuilt_unchanged || waiting[i] < 0;
                        waiting[i] = -1;
                    }
                }
            }
        }
        for (const int w : waiting) {
            if (w >= 0) worst_wait = std::max(worst_wait, frame - w + 1);
        }
        ++frame;
        return boxes;
    }
};

TEST(VoxelCarryOver, AChangeOverTheBudgetIsRebuiltInSlicesExactlyOnce) {
    CarryOver c;
    (void)c.step({}); // the first voxelisation rebuilds everything
    std::fill(c.rebuilt.begin(), c.rebuilt.end(), 0);
    const r::VoxelBox big{{2, 1, 2}, {9, 6, 9}}; // 8 x 6 x 8 = 384 voxels, six budgets
    int frames_with_work = 0;
    auto boxes = c.step(big);
    for (int f = 0; f < 40; ++f) {
        std::int64_t now = 0;
        for (const r::VoxelRegion& b : boxes) {
            now += voxels_of({b.lo, b.hi});
        }
        EXPECT_LE(now, 2 * CarryOver::k_budget); // a slab may overshoot by a row, not more
        frames_with_work += now > 0 ? 1 : 0;
        boxes = c.step({});
    }
    EXPECT_GE(frames_with_work, 6);
    EXPECT_TRUE(c.state.pending.boxes.empty());
    for (int z = 0; z < 16; ++z) {
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 16; ++x) {
                const bool inside = x >= 2 && x <= 9 && y >= 1 && y <= 6 && z >= 2 && z <= 9;
                EXPECT_EQ(c.rebuilt[c.index({x, y, z})], inside ? 1 : 0) << x << " " << y << " " << z;
            }
        }
    }
}

// The reviewer's case: a moving object keeps changing the low-x end while a
// change at the high-x end waits. A single bounding box taken from its low
// end never reached the far one.
TEST(VoxelCarryOver, ANearChangeEveryFrameDoesNotStarveAFarOne) {
    CarryOver c;
    (void)c.step({});
    c.rebuilt_unchanged = false; // the first voxelisation rebuilt everything
    const r::VoxelBox near_end{{0, 0, 0}, {5, 5, 5}};   // 216 voxels, over the budget
    const r::VoxelBox far_end{{11, 1, 9}, {15, 6, 14}}; // 5 x 6 x 6 = 180
    for (int f = 0; f < 300; ++f) {
        (void)c.step(f == 3 ? far_end : near_end);
        // The far change (frame index 4 here: the first step was frame 0) is
        // rebuilt within the bound, however busy the near end is.
        if (f == 3 + r::voxel_pending_bound(2048, CarryOver::k_budget)) {
            for (int z = 9; z <= 14; ++z) {
                for (int y = 1; y <= 6; ++y) {
                    for (int x = 11; x <= 15; ++x) EXPECT_GE(c.rebuilt[c.index({x, y, z})], 1);
                }
            }
        }
    }
    EXPECT_LE(c.worst_wait, r::voxel_pending_bound(2048, CarryOver::k_budget));
    EXPECT_FALSE(c.rebuilt_unchanged);
}

TEST(VoxelCarryOver, EveryChangedVoxelIsRebuiltWithinTheBoundUnderRandomChanges) {
    std::mt19937 rng(2026);
    const auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    for (int run = 0; run < 20; ++run) {
        CarryOver c;
        (void)c.step({});
        for (int f = 0; f < 400; ++f) {
            r::VoxelBox changed; // most frames change nothing
            if (rnd(0, 2) != 0) {
                const glm::ivec3 a(rnd(0, 15), rnd(0, 7), rnd(0, 15));
                changed = {a, a + glm::ivec3(rnd(0, 7), rnd(0, 4), rnd(0, 7))};
            }
            (void)c.step(changed);
        }
        EXPECT_LE(c.worst_wait, r::voxel_pending_bound(2048, CarryOver::k_budget)) << "run " << run;
    }
}

TEST(VoxelCarryOver, ScrollSlabsTakeTheirVoxelsOutOfTheQueueAndKeepItInsideTheVolume) {
    CarryOver c;
    (void)c.step({});
    // Queue a big change, then scroll the volume by 4 in x: the slab of the
    // 4 new columns (volume x 12..15, absolute 16..19) is rebuilt anyway.
    (void)c.step({{0, 0, 0}, {15, 7, 15}}); // a whole-volume change: queued, a share rebuilt
    ASSERT_FALSE(c.state.pending.boxes.empty());
    std::int64_t queued_before = 0;
    for (const r::VoxelBox& b : c.state.pending.boxes) queued_before += voxels_of(b);
    c.volume.base = {4, 0, 0};
    const auto boxes = c.step({});
    // The queue lost the columns that left (absolute x < 4) and none of what
    // the slab covers is left in it.
    const r::VoxelBox slab_abs{{16, 0, 0}, {19, 7, 15}};
    for (const r::VoxelBox& b : c.state.pending.boxes) {
        EXPECT_GE(b.lo.x, 4);
        EXPECT_FALSE(boxes_overlap(b, slab_abs));
    }
    // The rebuilt boxes are disjoint (nothing is rebuilt twice in a frame).
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        for (std::size_t j = i + 1; j < boxes.size(); ++j) {
            EXPECT_FALSE(boxes_overlap({boxes[i].lo, boxes[i].hi}, {boxes[j].lo, boxes[j].hi}));
        }
    }
    ASSERT_GE(boxes.size(), 1U);
    EXPECT_EQ(boxes[0].lo.x, 12); // the slab first (volume indices)
    std::int64_t queued_after = 0;
    for (const r::VoxelBox& b : c.state.pending.boxes) queued_after += voxels_of(b);
    EXPECT_LE(queued_after, queued_before); // some left the volume, some were covered, a share was rebuilt
}

TEST(VoxelCarryOver, AChangedSignatureRebuildsEverythingAndDropsTheQueue) {
    CarryOver c;
    (void)c.step({});
    (void)c.step({{0, 0, 0}, {15, 7, 15}});
    ASSERT_FALSE(c.state.pending.boxes.empty());
    const auto boxes = c.step({}, /*signature=*/2);
    ASSERT_EQ(boxes.size(), 1U);
    EXPECT_EQ(boxes[0].lo, glm::ivec3(0));
    EXPECT_EQ(boxes[0].hi, c.volume.dims - 1);
    EXPECT_TRUE(c.state.pending.boxes.empty());
    EXPECT_TRUE(c.step({}, 2).empty()); // nothing left to do
}

TEST(VoxelCarryOver, ScrollingAlongAllThreeAxesStillLeavesRoomForTheQueue) {
    CarryOver c;
    (void)c.step({});
    (void)c.step({{0, 0, 0}, {15, 7, 15}});
    ASSERT_FALSE(c.state.pending.boxes.empty());
    c.volume.base = {2, 1, 3}; // three slabs
    const auto boxes = c.step({});
    // Three slabs and a carried share: within the clip slots, so not the
    // whole-volume fallback of clip_boxes.
    EXPECT_LE(boxes.size(), static_cast<std::size_t>(r::k_voxel_clip_slots));
    EXPECT_GE(boxes.size(), 3U);
    EXPECT_FALSE(boxes.size() == 1U && boxes[0].lo == glm::ivec3(0) &&
                 boxes[0].hi == c.volume.dims - 1);
}

} // namespace
