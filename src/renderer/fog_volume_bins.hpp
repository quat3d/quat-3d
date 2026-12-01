#pragma once

// FogVolumeBins — bins the frame's local fog volumes into R10.1's clustered
// grid on the GPU (fog_volume_cull.slang; ROADMAP R13.3, #212): a compute
// pass, one thread per cluster, writes each cluster's (offset, count) and
// the indices of the volumes whose bounding sphere overlaps it, after the
// light cull built the cluster parameters. fog_scatter.slang then tests a
// froxel's cluster list instead of every volume. Renderer-internal; owned by
// FogPass.

#include <cstdint>
#include <expected>
#include <string>

#include <vulkan/vulkan.h>

#include "compute_kernel.hpp"
#include "engine/core/error.hpp"
#include "engine/renderer/light_clusters.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {
struct ClusteredLights;
}

namespace engine::renderer::detail {

// Index-list capacity: an average of 64 volumes per cluster. A cluster
// whose list does not fit is marked overflowed and its froxels test every
// volume (fog_volume_cull.slang), so a frame asking for more is only
// slower.
inline constexpr std::uint32_t fog_volume_bin_capacity = cluster_count * 64;

class FogVolumeBins {
public:
    [[nodiscard]] static std::expected<FogVolumeBins, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    // The lists' buffers (bound by fog_scatter whether or not a frame bins).
    [[nodiscard]] VkDeviceAddress grid_address() const { return grid_address_; }
    [[nodiscard]] VkDeviceAddress indices_address() const { return indices_address_; }
    [[nodiscard]] static constexpr VkDeviceSize grid_bytes() {
        return sizeof(std::uint32_t) * 2 * cluster_count;
    }
    [[nodiscard]] static constexpr VkDeviceSize indices_bytes() {
        return sizeof(std::uint32_t) * fog_volume_bin_capacity;
    }

    // Records the reset and the cull of `count` volumes (the FogVolumeGpu
    // buffer at `volumes`, `volumes_bytes` long) against `clusters`' grid.
    // `capacity` (entries of the index list) is clamped to
    // fog_volume_bin_capacity; 0 means that. Returns the grid and index
    // handles a consumer reads.
    struct Lists {
        rhi::ResourceHandle grid;
        rhi::ResourceHandle indices;
    };
    // Fails only when the frame's descriptor buffer cannot be created.
    [[nodiscard]] std::expected<Lists, core::Error>
    add_to_graph(rhi::RenderGraph& graph, const ClusteredLights& clusters, VkDeviceAddress volumes,
                 VkDeviceSize volumes_bytes, std::uint32_t count, std::uint32_t capacity);

private:
    const rhi::Device*             device_ = nullptr;    // non-owning
    rhi::GpuAllocator*             allocator_ = nullptr; // non-owning
    // Referenced by the descriptor buffers: lives as long as this object
    // (FogPass holds it on the heap, so moves of the pass do not move it).
    rhi::DescriptorBufferFunctions fns_{};
    ComputeKernel                  kernel_;
    rhi::DescriptorBuffer          descriptor_; // this frame's (one FogPass per frame slot)
    rhi::GpuBuffer        grid_;
    rhi::GpuBuffer        indices_;
    rhi::GpuBuffer        counter_;
    VkDeviceAddress       grid_address_ = 0;
    VkDeviceAddress       indices_address_ = 0;
    VkDeviceAddress       counter_address_ = 0;
};

} // namespace engine::renderer::detail
