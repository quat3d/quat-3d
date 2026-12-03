#include "voxel_scene_terrain.hpp"

#include <algorithm>
#include <cstddef>

namespace engine::renderer::detail {

TerrainDispatches build_terrain_dispatches(std::span<const TerrainHeightTile> terrain,
                                           std::span<const VoxelVolume> volumes,
                                           std::span<const std::vector<VoxelRegion>> clips) {
    TerrainDispatches out;
    const std::size_t levels = std::min(volumes.size(), clips.size());
    for (const TerrainHeightTile& t : terrain) {
        if (t.view == VK_NULL_HANDLE || !(t.size_m > 0.0F) || t.resolution == 0) continue;
        bool used = false;
        bool full = false;
        for (std::size_t i = 0; i < levels && !full; ++i) {
            const VoxelVolume& vol = volumes[i];
            const glm::vec3 lo = vol.min_corner();
            const float vs = vol.voxel_size;
            if (t.base_y + t.max_height < lo.y ||
                t.base_y + t.min_height > lo.y + static_cast<float>(vol.dims.y) * vs) {
                continue;
            }
            for (std::size_t c = 0; c < clips[i].size(); ++c) {
                const VoxelRegion& clip = clips[i][c];
                const glm::ivec2 c0 =
                    glm::max(glm::ivec2(glm::floor((t.origin_xz - glm::vec2(lo.x, lo.z)) / vs)),
                             glm::ivec2(clip.lo.x, clip.lo.z));
                const glm::ivec2 c1 = glm::min(
                    glm::ivec2(glm::ceil((t.origin_xz + t.size_m - glm::vec2(lo.x, lo.z)) / vs)),
                    glm::ivec2(clip.hi.x + 1, clip.hi.z + 1));
                if (c0.x >= c1.x || c0.y >= c1.y) continue;
                if (!used && out.views.size() >= k_terrain_slots) { // a vast terrain: open issue
                    full = true;
                    break;
                }
                used = true;
                TerrainDispatch td;
                td.push.origin_xz = t.origin_xz;
                td.push.size_m = t.size_m;
                td.push.base_y = t.base_y;
                td.push.first = c0;
                td.push.count = glm::uvec2(c1 - c0);
                td.push.tile = static_cast<std::uint32_t>(out.views.size());
                td.push.level = static_cast<std::uint32_t>(i);
                td.push.clip = static_cast<std::uint32_t>(c);
                out.tiles.push_back(td);
            }
        }
        if (used) out.views.push_back(t.view);
    }
    return out;
}

} // namespace engine::renderer::detail
