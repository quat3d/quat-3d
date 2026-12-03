#pragma once

// What changed in the voxel scene since its last voxelisation (R15.1; R15.2
// in world space, so a scroll alone changes nothing): the frame's draws and
// terrain tiles against the last frame's, as the world boxes of what
// appeared, disappeared, moved or deforms. Each level then rebuilds the
// voxels of those boxes it holds (dirty_box). Private to voxel_scene.cpp.
// Renderer-internal.
//
// The diff runs once a frame, not once per level, and costs little when
// nothing changed: a draw whose instance records hash as last frame's is
// skipped whole (#491 review: tens of thousands of placements a frame). Only
// a draw that changed is diffed instance by instance — in list order with a
// bounded lookahead, or as multisets of hashes when the list was reordered
// — so placements gathered in or out at the volume's edge, or one entity of
// many moving, change only their own boxes.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/terrain_height_source.hpp"
#include "engine/renderer/voxel_regions.hpp"

namespace engine::renderer::detail {

// An axis-aligned world box (empty when lo > hi).
struct WorldBox {
    glm::vec3 lo{1e30F};
    glm::vec3 hi{-1e30F};
    [[nodiscard]] bool empty() const { return lo.x > hi.x; }
};

// One instance as the last voxelisation saw it.
struct InstanceRecord {
    std::uint64_t hash = 0; // the draw key + the instance record
    WorldBox      box;
};

// One draw as the last voxelisation saw it.
struct DrawRecord {
    std::uint64_t key = 0;         // mesh, material, skinned buffer
    std::uint64_t hash = 0;        // the key + every instance record, in order
    bool          skinned = false; // deforms past its bounds every frame
    WorldBox      bounds;          // every instance (grown when skinned)
    std::vector<InstanceRecord> instances; // in list order (empty when skinned)
};

struct TileRecord {
    std::uint64_t key = 0;  // origin, size
    std::uint64_t hash = 0; // the key + what the tile holds
    WorldBox      box;
};

class SceneChanges {
public:
    // Diffs this frame's draws and tiles against the last call's, keeps
    // them for the next, and returns the world boxes that changed (valid
    // until the next call). The first call reports every draw and tile.
    [[nodiscard]] std::span<const WorldBox> update(const InstancedDrawList* draws,
                                                   std::span<const TerrainHeightTile> tiles);

    // This frame's draws, in draw order: their bounds pick the levels each
    // draw is dispatched for.
    [[nodiscard]] std::span<const DrawRecord> draws() const { return draws_; }
    // Instances the last update() went through one by one (those of the
    // draws whose hash changed): 0 for a frame like the last.
    [[nodiscard]] std::size_t instances_diffed() const { return instances_diffed_; }

private:
    std::vector<DrawRecord> draws_;
    std::vector<TileRecord> tiles_;
    std::vector<WorldBox>   changed_;
    std::size_t             instances_diffed_ = 0;
};

// The absolute voxels a world box touches in `volume`, one voxel of margin
// (conservative voxelisation reaches into it); empty where it misses.
[[nodiscard]] VoxelBox world_voxel_box(const VoxelVolume& volume, const WorldBox& box);

// The voxels of `volume` to rebuild for the `changed` world boxes, clipped
// to the volume; boxes inside `covered` (absolute; the scroll slabs,
// rebuilt anyway) are left out.
[[nodiscard]] VoxelBox dirty_box(std::span<const WorldBox> changed, const VoxelVolume& volume,
                                 std::span<const VoxelBox> covered = {});

} // namespace engine::renderer::detail
