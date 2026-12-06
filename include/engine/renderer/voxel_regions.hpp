#pragma once

// Toroidal addressing of the tier-0 GI tracer's voxel scene (R15.2, #344):
// which voxels a voxelisation rebuilds. CPU reference of the clip boxes
// lib/gi_voxels.slang reads.
//
// The voxel images are addressed toroidally, as the probes are (probe_storage
// in probe_grid.hpp): an absolute lattice voxel is stored at that coordinate
// wrapped into the volume's dims, so a voxel keeps its texel, and its
// content, while the volume scrolls. A scroll then rebuilds only the voxels
// that entered: up to three slabs, one per axis the volume moved along (a
// clipmap update; Tanner, Migdal, Jones, "The Clipmap: A Virtual Mipmap",
// SIGGRAPH 1998). What changed in the scene (a draw that moved, a terrain
// tile that streamed in) is tracked in absolute voxel coordinates too, so a
// scroll alone does not invalidate it.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/probe_grid.hpp"

namespace engine::renderer {

// A box of absolute lattice voxels (inclusive), independent of where the
// volume stands.
struct VoxelBox {
    glm::ivec3 lo{0};
    glm::ivec3 hi{-1};
    [[nodiscard]] bool empty() const { return glm::any(glm::greaterThan(lo, hi)); }
    [[nodiscard]] bool operator==(const VoxelBox&) const = default;
};

// The smallest box holding both.
[[nodiscard]] VoxelBox box_union(const VoxelBox& a, const VoxelBox& b);

// The absolute voxels a world-space box touches, grown by `margin` voxels and
// clipped to `volume` (it only matters while the volume holds it: a part
// outside enters later in a scroll slab, which rebuilds it anyway).
[[nodiscard]] VoxelBox voxel_box_of(const VoxelVolume& volume, const glm::vec3& lo,
                                    const glm::vec3& hi, int margin);

// `box` in `volume`'s indices, clipped to it (empty when it misses).
[[nodiscard]] VoxelRegion region_in(const VoxelVolume& volume, const VoxelBox& box);

// Voxels one level rebuilds for scene changes in one frame (#670): a terrain
// tile that streams in, or a big object that moves, re-voxelises its whole
// footprint, which as one dispatch is a frame-time spike. The rest of the
// changed box waits (split_voxel_budget) and is rebuilt over the next frames,
// so the scene is stale for a few frames instead of one frame being long.
// Scroll slabs are not budgeted: their voxels still hold what scrolled out,
// which would show the wrong geometry. An eighth of the largest volume
// (k_voxel_dims_max).
inline constexpr std::int64_t k_voxel_dirty_budget = 128 * 64 * 128 / 8;

// `pending` split into the box to rebuild now (at most `max_voxels`) and the
// box that waits: a slab from the low end of the longest axis, at least one
// voxel thick, so both are boxes and `later` is empty once it all fits.
struct VoxelBudgetSplit {
    VoxelBox now;
    VoxelBox later;
};
[[nodiscard]] VoxelBudgetSplit split_voxel_budget(const VoxelBox& pending,
                                                  std::int64_t max_voxels);

// The texel of volume index `p` (toroidal storage): the absolute voxel
// wrapped into the dims. Mirrors voxel_texel in lib/gi_voxels.slang (before
// the level's z offset).
[[nodiscard]] glm::ivec3 voxel_storage(const VoxelVolume& volume, const glm::ivec3& p);

// The voxels of `now` that `before` did not hold, as disjoint regions of
// `now`: one slab per axis the volume moved along, the first spanning the
// whole volume across it, each later one excluding the earlier axes' slabs
// (at most three; with the region around what changed, a level's
// k_voxel_clip_slots clip boxes). The whole volume when the two do not
// overlap or differ in size.
[[nodiscard]] std::vector<VoxelRegion> scroll_slabs(const VoxelVolume& before,
                                                    const VoxelVolume& now);

// The boxes of one voxelisation, ready for the GPU: `boxes` without the empty
// ones, or the whole volume when more than k_voxel_clip_slots are left. The
// terrain and resolve dispatches index the GPU's boxes by their position in
// this list, and make_gpu_voxel_scene (probe_grid.hpp) silently drops empty
// boxes and any past the slots, so a list that is not compacted once could
// make GPU box c a different box than CPU box c (#501). The dispatches and
// the constants are built from this one list.
[[nodiscard]] std::vector<VoxelRegion> clip_boxes(std::vector<VoxelRegion> boxes,
                                                  const VoxelVolume& volume);

// The index of the first of `clips` holding `p`, or -1. A voxel in several
// boxes belongs to the first: the voxeliser accumulates and the resolve
// writes it only for that box, so it is built exactly once.
[[nodiscard]] int voxel_clip_owner(std::span<const VoxelRegion> clips, const glm::ivec3& p);

// The voxel scene gathers the placements whose bounds touch the coarsest
// level's volume grown by this many of its voxels: a placement that enters
// or leaves the gathered set when the volume scrolls then lies beyond the
// voxels the last voxelisation kept (a record's box has one voxel of
// margin), inside the scroll slabs, so the change dirties nothing else. One
// voxel is the exact bound (the cull tests a bounding sphere, which holds
// the box the record uses, so a placement that entered missed the old grown
// volume by a voxel or more); the second absorbs the rounding of the
// transformed corners and of the cull planes, which the exact bound has no
// room for. (No test can tell 1 from 2 short of a placement landing within
// a rounding error of the bound.)
inline constexpr int k_voxel_gather_margin = 2;

// The cull matrix (an orthographic view-projection, Vulkan [0, 1] depth)
// of that grown box, for scene::append_instanced_draws.
[[nodiscard]] glm::mat4 voxel_gather_cull(const VoxelVolume& coarsest);

} // namespace engine::renderer
