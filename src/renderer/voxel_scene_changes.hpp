#pragma once

// What changed in the voxel scene since a level's last voxelisation
// (R15.1; R15.2 in absolute voxel coordinates, so a scroll alone changes
// nothing): the frame's draw batches and terrain tiles as records with the
// voxels they touch, and the box around those that appeared, disappeared,
// moved or deform. Private to voxel_scene.cpp. Renderer-internal.

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/terrain_height_source.hpp"
#include "engine/renderer/voxel_regions.hpp"

namespace engine::renderer::detail {

// A batch's identity, transforms and world bounds, computed once a frame
// (the levels differ only in the voxels the bounds touch).
struct Footprint {
    std::uint64_t key = 0;  // mesh, material, skinned buffer
    std::uint64_t hash = 0; // key + instance transforms
    bool          skinned = false;
    glm::vec3     lo{1e30F};
    glm::vec3     hi{-1e30F};
};
[[nodiscard]] Footprint footprint(const InstancedDraw& d, const InstancedDrawList& list);

// One draw batch or terrain tile as a level's last voxelisation saw it: its
// identity, a hash of what it held, and the absolute voxels it touched
// (clipped to the volume of the time: a part outside entered later in a
// scroll slab, which rebuilt it).
struct SceneRecord {
    std::uint64_t key = 0;
    std::uint64_t hash = 0;
    bool          always_dirty = false; // deforms every frame (skinned)
    VoxelBox      box{};
};

[[nodiscard]] SceneRecord batch_record(const Footprint& f, const VoxelVolume& volume);
[[nodiscard]] SceneRecord tile_record(const TerrainHeightTile& t, const VoxelVolume& volume);

// The voxels to rebuild: the old and new boxes of every record that
// appeared, disappeared, changed or always changes. Records are matched by
// key and occurrence: several can share a key (InstancedMesh buckets split by
// LOD bias, an entity draw beside an InstancedMesh of the same mesh), and the
// n-th of a key now is compared with the n-th of the last voxelisation, so
// none reads as new.
[[nodiscard]] VoxelBox dirty_box(std::span<const SceneRecord> before,
                                 std::span<const SceneRecord> now);

} // namespace engine::renderer::detail
