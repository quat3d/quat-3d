#pragma once

// Private: the GPU jobs of TerrainVistaSynth (R27.1) — the world pass, an
// erosion block and a tile composition — their resources and how each
// records its dispatches. terrain_vista_synth.cpp schedules them.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <future>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/shader_reflection.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/talus_relax.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"

namespace engine::rhi {
class Device;
}

namespace engine::renderer::vista_detail {

// One shader's set layout, reflected binding slots and entry-point
// pipelines (hot-reloadable through the pipeline cache).
struct KernelSet {
    rhi::DescriptorSetLayout          layout;
    std::vector<std::uint32_t>        slots; // binding of each requested resource
    std::vector<rhi::ManagedPipeline> pipelines;
    std::uint32_t                     push_bytes = 0;
};

[[nodiscard]] std::expected<KernelSet, core::Error>
create_kernel_set(const rhi::Device& device, const rhi::DescriptorBufferFunctions& fns,
                  rhi::PipelineCache& cache, const std::string& spv,
                  std::span<const rhi::BindingRequest> resources,
                  std::span<const char* const> entries, std::uint32_t push_bytes);

// Shared GPU context of the jobs.
struct Context {
    const rhi::Device*             device = nullptr;
    rhi::GpuAllocator*             allocator = nullptr;
    rhi::DescriptorBufferFunctions fns{};
    KernelSet                      world;   // terrain_world.slang
    KernelSet                      block;   // terrain_vista_block.slang
    KernelSet                      compose; // terrain_vista_compose.slang
    KernelSet                      synth;   // terrain_synth.slang (erosion + relaxation)
    VkDeviceSize                   max_storage_range = 0;

    [[nodiscard]] std::expected<rhi::GpuBuffer, core::Error> local(VkDeviceSize bytes,
                                                                   VkBufferUsageFlags extra = 0) const;
    [[nodiscard]] std::expected<rhi::GpuBuffer, core::Error> host(VkDeviceSize bytes,
                                                                  VkBufferUsageFlags usage) const;
    [[nodiscard]] std::expected<rhi::GpuBuffer, core::Error> readback(VkDeviceSize bytes) const;
    [[nodiscard]] std::expected<VkEvent, core::Error> event() const;
};

// Graph-level description of what a recorded slice touches.
struct Touch {
    VkBuffer     buffer = VK_NULL_HANDLE;
    VkDeviceSize bytes = 0;
    bool         written = false;
};

// --- World ------------------------------------------------------------------
struct WorldJob {
    enum class Phase : std::uint8_t { initialising, simulating, reading, finishing, ready, failed };

    terrain::VistaParams params{};
    Phase                phase = Phase::initialising;
    std::uint32_t        res = 0;
    std::uint32_t        next_step = 0;
    std::uint32_t        cur = 0; // bit 1 height half, bit 0 area half

    std::future<terrain::StreamPowerState> init;   // CPU worker
    std::vector<float>                     uplift; // the initial state's mask (finishing needs it)
    std::future<terrain::WorldMap>         finish; // CPU worker
    std::shared_ptr<const terrain::WorldMap> map;

    VkDevice              device = VK_NULL_HANDLE;
    VkEvent               done = VK_NULL_HANDLE;
    rhi::GpuBuffer        uniforms, height, area, uplift_buffer, inv, result;
    rhi::DescriptorBuffer descriptor;
    rhi::GpuBuffer        staging;       // host -> device: initial heights + uplift, then the map
    rhi::GpuBuffer        world;         // device-local float4 per texel: the finished map
    bool                  world_pending = false; // the map's staging copy is not recorded yet

    WorldJob() = default;
    WorldJob(const WorldJob&) = delete;
    WorldJob& operator=(const WorldJob&) = delete;
    ~WorldJob();

    [[nodiscard]] std::size_t texels() const { return static_cast<std::size_t>(res) * res; }
    // Starts the GPU side from the finished initial state.
    [[nodiscard]] std::expected<void, core::Error> start(const Context& ctx,
                                                         const terrain::StreamPowerState& s);
    // Uploads a finished map for the blocks and compositions.
    [[nodiscard]] std::expected<void, core::Error> upload_map(const Context& ctx);
    // Records stream-power steps [first, first + steps) starting from the
    // ping-pong halves `cur` (the initial upload before step 0, the readback
    // after the last step). Arguments, not members: recording runs when the
    // graph executes, after the scheduler has moved the job along.
    void record(const Context& ctx, VkCommandBuffer cmd, std::uint32_t first, std::uint32_t steps,
                std::uint32_t cur_at_start) const;
    // The ping-pong halves after `steps` more steps from `c`.
    [[nodiscard]] static std::uint32_t advance(std::uint32_t c, std::uint32_t steps);
    // Records the finished map's staging copy (once, before its first use).
    void record_map_upload(VkCommandBuffer cmd) const;
    void touches(std::vector<Touch>& out) const;
};

// --- Erosion block ----------------------------------------------------------
struct BlockJob {
    enum class Phase : std::uint8_t { queued, running, ready, failed };

    terrain::TerrainParams params{}; // the shape (world_tile unused)
    glm::ivec2             centre{0, 0};
    Phase                  phase = Phase::queued;
    std::shared_ptr<WorldJob> world;
    terrain::VistaBlockLayout layout{};
    std::uint32_t          steps = 0;
    terrain::TalusPyramid  pyramid;
    std::vector<terrain::TalusOp> talus;
    std::uint32_t          next_unit = 0;
    std::uint64_t          last_used = 0; // request serial, for eviction

    rhi::GpuBuffer        synth_uniforms, block_uniforms, perm, height, water, sediment, flux,
                          flow, out, relax;
    rhi::DescriptorBuffer synth_descriptor, block_descriptor;
    rhi::GpuBuffer        result; // float2 per texel: eroded height, water (kept)

    [[nodiscard]] std::size_t texels() const {
        return static_cast<std::size_t>(layout.block_resolution) * layout.block_resolution;
    }
    [[nodiscard]] std::uint32_t units() const {
        // init, steps, (relax_load + talus ops), store
        return 2 + steps + (talus.empty() ? 0 : 1 + static_cast<std::uint32_t>(talus.size()));
    }
    [[nodiscard]] std::uint64_t cost(std::uint32_t unit) const;
    [[nodiscard]] std::expected<void, core::Error> start(const Context& ctx);
    void record(const Context& ctx, VkCommandBuffer cmd, std::uint32_t first,
                std::uint32_t count) const;
    // Frees the simulation scratch once the result is stored.
    void release_scratch();
    void touches(std::vector<Touch>& out) const;
};

// --- Tile composition -------------------------------------------------------
struct ComposeJob {
    std::uint64_t          id = 0;
    terrain::TerrainParams params{};
    std::shared_ptr<WorldJob> world;
    std::array<std::shared_ptr<BlockJob>, 4> blocks;

    VkDevice              device = VK_NULL_HANDLE;
    VkEvent               done = VK_NULL_HANDLE;
    rhi::GpuBuffer        uniforms, perm, height, fields, readback;
    rhi::GpuImage         image, fields_image;
    rhi::DescriptorBuffer descriptor;

    ComposeJob() = default;
    ComposeJob(const ComposeJob&) = delete;
    ComposeJob& operator=(const ComposeJob&) = delete;
    ~ComposeJob();

    [[nodiscard]] std::uint32_t res() const { return params.resolution; }
    [[nodiscard]] std::size_t texels() const { return static_cast<std::size_t>(res()) * res(); }
    [[nodiscard]] std::expected<void, core::Error> start(const Context& ctx);
    void record(const Context& ctx, VkCommandBuffer cmd) const;
    void touches(std::vector<Touch>& out) const;
};

// A compute -> compute memory barrier between dependent dispatches.
void compute_barrier(VkCommandBuffer cmd);

// The seed's permutation as uint[512] into a host-visible buffer.
[[nodiscard]] std::expected<rhi::GpuBuffer, core::Error> permutation_buffer(const Context& ctx,
                                                                             std::uint32_t seed);

} // namespace engine::renderer::vista_detail
