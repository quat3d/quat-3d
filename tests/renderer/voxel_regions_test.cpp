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
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/voxel_regions.hpp"
#include "renderer/voxel_scene_changes.hpp"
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

TEST(VoxelRegions, OnlyChangedRecordsDirtyTheirBoxes) {
    namespace d = engine::renderer::detail;
    const r::VoxelBox box_a{{0, 0, 0}, {2, 2, 2}};
    const r::VoxelBox box_b{{10, 0, 0}, {12, 1, 1}};
    const r::VoxelBox moved_b{{14, 0, 0}, {16, 1, 1}};
    const std::vector<d::SceneRecord> before{{1, 100, false, box_a}, {2, 200, false, box_b}};
    // Nothing changed: no box.
    EXPECT_TRUE(d::dirty_box(before, before).empty());
    // b moved: its old and new boxes.
    const std::vector<d::SceneRecord> moved{{1, 100, false, box_a}, {2, 201, false, moved_b}};
    const r::VoxelBox dirty = d::dirty_box(before, moved);
    EXPECT_EQ(dirty.lo, glm::ivec3(10, 0, 0));
    EXPECT_EQ(dirty.hi, glm::ivec3(16, 1, 1));
    // b removed: its old box; a new record: its box.
    const std::vector<d::SceneRecord> removed{{1, 100, false, box_a}};
    EXPECT_EQ(d::dirty_box(before, removed), box_b);
    EXPECT_EQ(d::dirty_box(removed, before), box_b);
    // Two records with one key are matched in order (an instanced mesh's
    // LOD buckets): unchanged, they dirty nothing.
    const std::vector<d::SceneRecord> twins{{3, 1, false, box_a}, {3, 2, false, box_b}};
    EXPECT_TRUE(d::dirty_box(twins, twins).empty());
    // A skinned record is dirty every time.
    const std::vector<d::SceneRecord> skinned{{4, 1, true, box_a}};
    EXPECT_EQ(d::dirty_box(skinned, skinned), box_a);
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
