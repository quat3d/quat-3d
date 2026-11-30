#pragma once

// Private to voxel_scene.cpp (voxelisation) and voxel_tracer.cpp (the probe
// rays): VoxelTracer's state. Renderer-internal.

#include <array>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "compute_kernel.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "tracked_image.hpp"

namespace engine::renderer {

// Mirrors TraceConstants in gi_probe_trace.slang (std140, 64 bytes).
struct GiTraceConstants {
    glm::vec4 sun_dir{0.0F, 1.0F, 0.0F, 0.0F}; // xyz toward the sun, w sky mode
    glm::vec4 sun_radiance{0.0F};              // rgb colour x intensity, w IBL bound
    glm::vec4 ambient{0.0F};                   // rgb flat ambient, w IBL intensity
    glm::vec4 misc{0.0F};                      // x environment LOD for misses, y lights bound
};
static_assert(sizeof(GiTraceConstants) == 64, "must match gi_probe_trace.slang");

struct VoxelTracer::Impl {
    struct FrameSlot {
        rhi::GpuBuffer        voxel_constants; // GpuVoxelScene
        VkDeviceAddress       voxel_address = 0;
        rhi::GpuBuffer        trace_constants; // GiTraceConstants
        VkDeviceAddress       trace_address = 0;
        rhi::DescriptorBuffer voxelize, terrain, resolve, trace;
        InstanceBuffer        instances; // the voxelised draws' transforms
    };

    const rhi::Device*             device = nullptr;
    rhi::GpuAllocator*             allocator = nullptr;
    rhi::DescriptorBufferFunctions fns{};
    detail::ComputeKernel          voxelize, terrain, resolve, trace;
    rhi::Sampler                   texture_sampler; // material textures: repeat, trilinear
    rhi::Sampler                   clamp_sampler;   // heights and atlases: clamp, bilinear
    std::vector<FrameSlot>         slots;

    // Bound where the frame has none (never read then).
    EmptyLightClusters empty_lights;
    IblMaps            fallback_ibl;

    detail::TrackedImage albedo, normals, emission;
    rhi::GpuBuffer       accum; // VOXEL_ACCUM_STRIDE uints per voxel
    VkDeviceAddress      accum_address = 0;
    VkDeviceSize         accum_bytes = 0;
    bool                 accum_zeroed = false;
    glm::ivec3           dims{0}; // the images' voxel dims

    // This frame's imports of the volume images (valid in prepare()'s graph).
    rhi::ResourceHandle h_albedo{}, h_normals{}, h_emission{};

    VoxelVolume   volume{};
    bool          voxelised = false;
    std::uint64_t signature = 0;
    std::uint64_t voxelisation_count = 0;

    // (Re)creates the volume images and the accumulation buffer for `d`.
    [[nodiscard]] std::expected<void, core::Error> ensure(const glm::ivec3& d);
};

// Builds `impl.trace` (gi_probe_trace; voxel_tracer.cpp).
[[nodiscard]] std::expected<void, core::Error>
build_voxel_trace_kernel(VoxelTracer::Impl& impl, rhi::PipelineCache& cache,
                         const std::string& cooked_shader_dir);

} // namespace engine::renderer
