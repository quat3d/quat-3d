#pragma once

// The terrain half of the GI voxel scene's voxelisation (R15.1; split from
// voxel_scene.cpp, #501): which terrain tiles to dispatch for which clip box
// of which level. Private to voxel_scene.cpp. Renderer-internal.

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/terrain_height_source.hpp"
#include "voxel_tracer_impl.hpp"

namespace engine::renderer::detail {

inline constexpr std::uint32_t k_terrain_slots = gi_terrain_tiles;

// Mirrors TerrainVoxelizePush in gi_voxelize_terrain.slang (48 bytes).
struct TerrainVoxelizePush {
    glm::vec2     origin_xz{0.0F};
    float         size_m = 0.0F;
    float         base_y = 0.0F;
    glm::ivec2    first{0};
    glm::uvec2    count{0};
    std::uint32_t tile = 0;
    std::uint32_t level = 0; // the voxel cascade level this dispatch fills
    std::uint32_t clip = 0;  // the clip box this dispatch builds
    std::uint32_t pad = 0;
};
static_assert(sizeof(TerrainVoxelizePush) == 48, "must match gi_voxelize_terrain.slang");

struct TerrainDispatch {
    TerrainVoxelizePush push;
};

struct TerrainDispatches {
    std::vector<TerrainDispatch> tiles;
    // The height views the dispatches' `tile` indices name (one array slot
    // each, in first-use order).
    std::vector<VkImageView>     views;
};

// Each tile, per level and clip box, over the columns of the box that it
// covers. `volumes[l]` and `clips[l]` are level l's volume and its clip boxes
// (clip_boxes: the dispatch's `clip` is a position in this list, which the GPU
// reads the same way).
[[nodiscard]] TerrainDispatches
build_terrain_dispatches(std::span<const TerrainHeightTile> terrain,
                         std::span<const VoxelVolume> volumes,
                         std::span<const std::vector<VoxelRegion>> clips);

} // namespace engine::renderer::detail
