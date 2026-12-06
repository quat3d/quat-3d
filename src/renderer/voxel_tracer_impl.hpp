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
#include "engine/renderer/voxel_regions.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "tracked_image.hpp"
#include "voxel_scene_changes.hpp"

namespace engine::renderer {

// Words (uints) of one voxel's accumulation record: VOXEL_ACCUM_STRIDE in
// lib/gi_voxels.slang (tests/renderer/voxel_regions_test.cpp checks the two
// agree).
inline constexpr std::uint32_t gi_voxel_accum_words = 15;

// Terrain tiles the voxeliser and the far terrain march read (GI_TERRAIN_TILES
// in gi_voxelize_terrain.slang, TRACE_TERRAIN_TILES in gi_probe_trace.slang).
inline constexpr std::uint32_t gi_terrain_tiles = 16;

// Mirrors TraceConstants in gi_probe_trace.slang (std140, 320 bytes).
struct GiTraceConstants {
    glm::vec4 sun_dir{0.0F, 1.0F, 0.0F, 0.0F}; // xyz toward the sun, w sky mode
    glm::vec4 sun_radiance{0.0F};              // rgb colour x intensity, w IBL bound
    glm::vec4 ambient{0.0F};                   // rgb flat ambient, w IBL intensity
    // x environment LOD for misses, y lights bound, z terrain tiles, w far march (m)
    glm::vec4 misc{0.0F};
    std::array<glm::vec4, gi_terrain_tiles> tiles{}; // origin_xz, size m, base_y
};
static_assert(sizeof(GiTraceConstants) == 320, "must match gi_probe_trace.slang");

// A terrain tile as the tracer reads it this frame.
struct GiTerrainTile {
    VkImageView view = VK_NULL_HANDLE;
    glm::vec4   placement{0.0F}; // origin_xz, size m, base_y
};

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

    detail::TrackedImage albedo, normals, emission, positions;
    rhi::GpuBuffer       accum; // VOXEL_ACCUM_STRIDE uints per voxel
    VkDeviceAddress      accum_address = 0;
    VkDeviceSize         accum_bytes = 0;
    bool                 accum_zeroed = false;
    glm::ivec3           dims{0}; // the images' voxel dims

    // This frame's terrain tiles (prepare(); the far march in trace()).
    std::vector<GiTerrainTile> terrain_tiles;

    // This frame's imports of the volume images (valid in prepare()'s graph).
    rhi::ResourceHandle h_albedo{}, h_normals{}, h_emission{}, h_positions{};

    // One voxel cascade level (the volume of probe level l). The images
    // are addressed toroidally (voxel_regions.hpp): `volume` is where the
    // level stood at its last voxelisation, so the next one rebuilds only
    // the slabs a scroll brings in and the box around what changed.
    struct Level {
        VoxelVolume   volume{};
        bool          voxelised = false;
        std::uint64_t signature = 0; // dims, voxel size, terrain albedo (a change rebuilds everything)
        std::vector<VoxelRegion> last_regions;    // the clip boxes last rebuilt
        VoxelBox      pending{};     // changed voxels (absolute) still to rebuild, over the budget
    };
    std::array<Level, k_max_cascades> level{};
    detail::SceneChanges changes; // the draws and tiles of the last voxelisation
    int levels = 0;
    std::uint64_t voxelisation_count = 0;
    float hit_error_spacings = 0.0F; // hit_distance_error(), set by prepare()

    // (Re)creates the volume images (`l` levels of `d` stacked along z) and
    // the accumulation buffer (one level) for `d`.
    [[nodiscard]] std::expected<void, core::Error> ensure(const glm::ivec3& d, int l);
};

// Builds `impl.trace` (gi_probe_trace; voxel_tracer.cpp).
[[nodiscard]] std::expected<void, core::Error>
build_voxel_trace_kernel(VoxelTracer::Impl& impl, rhi::PipelineCache& cache,
                         const std::string& cooked_shader_dir);

} // namespace engine::renderer
