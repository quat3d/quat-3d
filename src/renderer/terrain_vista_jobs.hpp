#pragma once

// Private: the jobs of TerrainVistaSynth (R27.1) — a world (the shared CPU
// solve, uploaded), an erosion block and a tile composition — their
// resources and how each records its dispatches. terrain_vista_synth.cpp
// schedules them.

#include <array>
#include <atomic>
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

// `strict_float`: load without floating-point contraction
// (rhi::ShaderLoadOptions::strict_float), for kernels that port a CPU
// reference operation for operation (src/terrain is built with
// -ffp-contract=off).
[[nodiscard]] std::expected<KernelSet, core::Error>
create_kernel_set(const rhi::Device& device, const rhi::DescriptorBufferFunctions& fns,
                  rhi::PipelineCache& cache, const std::string& spv,
                  std::span<const rhi::BindingRequest> resources,
                  std::span<const char* const> entries, std::uint32_t push_bytes,
                  bool strict_float);

// Shared GPU context of the jobs.
struct Context {
    const rhi::Device*             device = nullptr;
    rhi::GpuAllocator*             allocator = nullptr;
    rhi::DescriptorBufferFunctions fns{};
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
    enum class Phase : std::uint8_t { building, ready, failed };

    terrain::VistaParams params{};
    Phase                phase = Phase::building;
    std::uint32_t        res = 0;

    // The world comes from terrain::world_map_for — the one CPU solve every
    // tile of this world shares, GPU or CPU (docs/terrain-synthesis.md,
    // "Determinism") — on a worker thread.
    std::shared_ptr<std::atomic<bool>>                    cancel = std::make_shared<std::atomic<bool>>(false);
    std::future<std::shared_ptr<const terrain::WorldMap>> build;
    std::uint32_t                                         build_polls = 0; // core::async_result_ready
    std::shared_ptr<const terrain::WorldMap>              map;

    rhi::GpuBuffer staging;               // host -> device: the map
    rhi::GpuBuffer world;                 // device-local float4 per texel
    bool           world_pending = false; // the staging copy is not recorded yet

    WorldJob() = default;
    WorldJob(const WorldJob&) = delete;
    WorldJob& operator=(const WorldJob&) = delete;
    ~WorldJob(); // cancels a build in flight (the synth drains it, not this)

    [[nodiscard]] std::size_t texels() const { return static_cast<std::size_t>(res) * res; }
    // Uploads the finished map for the blocks and compositions.
    [[nodiscard]] std::expected<void, core::Error> upload_map(const Context& ctx);
    // Records the map's staging copy (once, before its first use).
    void record_map_upload(VkCommandBuffer cmd) const;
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
