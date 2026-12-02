#pragma once

// MorphPass — morph-target (blend shape) compute pass (#302).
//
// Runs morph.slang once per morphed mesh, before the skinning pass: reads the
// base vertex buffer, the mesh's sparse per-vertex deltas
// (MeshAsset::morph_offsets / morph_deltas) and this frame's weights, and
// writes a morphed vertex buffer (asset::Vertex layout). A skinned mesh then
// skins the morphed vertices; any other draws them directly
// (DrawItem::skinned_vertices). Like SkinningPass it writes storage buffers
// and is recorded into the frame command buffer ahead of the render graph;
// its trailing barrier makes the output visible to the skinning pass's
// compute reads and to vertex fetch and vertex-shader reads (glTF 2.0
// 3.7.2.2: morphing applies before skinning).

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/managed_pipeline.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
}

namespace engine::renderer {

// One mesh to morph: device addresses + sizes of the inputs and the output
// (created with STORAGE + VERTEX + SHADER_DEVICE_ADDRESS usage), the vertex
// count and the weights (one float per target).
//
// Velocity (R11): when `prev_positions_out` is set, the positions are also
// morphed with `prev_weights` (last frame's; unset = `weights`) and written
// there, one float4 per vertex: the skinning pass's previous-position input
// for a skinned mesh, else DrawItem::prev_positions.
struct MorphDispatch {
    VkDeviceAddress vertices_in = 0;
    VkDeviceSize    vertices_in_size = 0;
    VkDeviceAddress offsets = 0; // vertex_count + 1 uint32
    VkDeviceSize    offsets_size = 0;
    VkDeviceAddress deltas = 0; // asset::MorphDelta
    VkDeviceSize    deltas_size = 0;
    VkDeviceAddress weights = 0;
    VkDeviceSize    weights_size = 0;
    VkDeviceAddress prev_weights = 0;
    VkDeviceAddress vertices_out = 0;
    VkDeviceSize    vertices_out_size = 0;
    VkDeviceAddress prev_positions_out = 0;
    VkDeviceSize    prev_positions_out_size = 0;
    std::uint32_t   vertex_count = 0;
};

class MorphPass {
public:
    [[nodiscard]] static std::expected<MorphPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    MorphPass() = default;
    MorphPass(MorphPass&&) noexcept = default;
    MorphPass& operator=(MorphPass&&) noexcept = default;
    MorphPass(const MorphPass&) = delete;
    MorphPass& operator=(const MorphPass&) = delete;

    // Records every dispatch into `cmd`, then one barrier from compute
    // storage writes to compute storage reads (skinning), vertex fetch and
    // vertex-shader storage reads (previous positions, by device address).
    // Nothing is recorded for an empty span. The descriptor buffers are
    // owned by the pass and rebuilt each call, so `cmd` must complete before
    // record() is called again on this instance.
    [[nodiscard]] std::expected<void, core::Error>
    record(VkCommandBuffer cmd, std::span<const MorphDispatch> dispatches);

private:
    const rhi::Device* device_    = nullptr;
    rhi::GpuAllocator* allocator_ = nullptr;

    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout       layout_;
    rhi::ManagedPipeline           pipeline_;
    std::vector<std::uint32_t>     slots_; // reflected binding of each resource

    std::vector<rhi::DescriptorBuffer> frame_descriptors_;
};

} // namespace engine::renderer
