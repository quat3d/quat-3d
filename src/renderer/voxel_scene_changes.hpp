#pragma once

// What changed in the voxel scene since a level's last voxelisation
// (R15.1; R15.2 in absolute voxel coordinates, so a scroll alone changes
// nothing): the frame's draw instances and terrain tiles as records with
// the voxels they touch, and the box around those that appeared,
// disappeared, moved or deform. Private to voxel_scene.cpp.
// Renderer-internal.

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/terrain_height_source.hpp"
#include "engine/renderer/voxel_regions.hpp"

namespace engine::renderer::detail {

// A batch's identity, world bounds and each instance's, computed once a
// frame (the levels differ only in the voxels the bounds touch).
struct InstanceFootprint {
    std::uint64_t hash = 0; // the batch key + the instance record
    glm::vec3     lo{1e30F};
    glm::vec3     hi{-1e30F};
};
struct Footprint {
    std::uint64_t key = 0; // mesh, material, skinned buffer
    bool          skinned = false;
    glm::vec3     lo{1e30F}; // every instance (grown for a skinned mesh)
    glm::vec3     hi{-1e30F};
    std::vector<InstanceFootprint> instances;
};
[[nodiscard]] Footprint footprint(const InstancedDraw& d, const InstancedDrawList& list);

// One instance or terrain tile as a level's last voxelisation saw it: its
// identity, a hash of what it held, and the absolute voxels it touched
// (clipped to the volume of the time: a part outside entered later in a
// scroll slab, which rebuilt it).
struct SceneRecord {
    std::uint64_t key = 0;
    std::uint64_t hash = 0;
    bool          always_dirty = false; // deforms every frame (skinned)
    VoxelBox      box{};
};

// A batch's records in `volume`: one per instance, or one for the whole
// draw when it is skinned (it deforms past its bounds every frame).
void append_records(const Footprint& f, const VoxelVolume& volume, std::vector<SceneRecord>& out);
// The absolute voxels a batch touches in `volume` (its instances' union).
[[nodiscard]] VoxelBox batch_box(const Footprint& f, const VoxelVolume& volume);
[[nodiscard]] SceneRecord tile_record(const TerrainHeightTile& t, const VoxelVolume& volume);

// The voxels of `volume` to rebuild: the boxes of every record that
// appeared or disappeared, and the old and new boxes of those that always
// change, clipped to `volume`; boxes inside `covered` (absolute; the scroll
// slabs, rebuilt anyway) are left out. Records are matched as a multiset of
// (key, hash): equal instances are interchangeable, so a batch whose
// instance list changes (placements culled in or out at the volume's edge,
// one entity of many moving) dirties only the instances that changed, and
// a scroll alone, which changes no instance, dirties nothing.
[[nodiscard]] VoxelBox dirty_box(std::span<const SceneRecord> before,
                                 std::span<const SceneRecord> now, const VoxelVolume& volume,
                                 std::span<const VoxelBox> covered = {});

} // namespace engine::renderer::detail
