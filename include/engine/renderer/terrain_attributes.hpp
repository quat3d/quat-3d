#pragma once

// Per-tile terrain surface attributes for the layered material (ROADMAP
// R26.1): curvature and flow accumulation baked on the GPU from a tile's
// heightmap (terrain_attributes.slang) into an RGBA8 image the terrain pass
// samples — r = concavity * 0.5 + 0.5 (hollows > 0.5, crests < 0.5), g = flow
// wetness (0 dry .. 1 water collects). engine::renderer::
// terrain_attributes_reference (terrain_material_gpu.hpp) is its CPU mirror.
//
// schedule() creates the image and queues its bake; rebake() queues a new
// bake of an existing image (its neighbourhood changed); record() (inside a
// compute pass of the frame graph, before the terrain draws) runs every
// queued bake and leaves the images in SHADER_READ_ONLY_OPTIMAL. A bake's
// scratch buffers are freed a few frames later by tick().
//
// Tile borders: a bake reads its tile and the loaded neighbours around it
// (an apron of apron_for() texels), so adjacent tiles agree on their shared
// edge; see terrain_attributes.slang.

#include <array>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

class TerrainAttributeBaker {
public:
    [[nodiscard]] static std::expected<TerrainAttributeBaker, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    TerrainAttributeBaker() = default;
    TerrainAttributeBaker(TerrainAttributeBaker&&) noexcept = default;
    TerrainAttributeBaker& operator=(TerrainAttributeBaker&&) noexcept = default;
    TerrainAttributeBaker(const TerrainAttributeBaker&) = delete;
    TerrainAttributeBaker& operator=(const TerrainAttributeBaker&) = delete;

    // Largest tile resolution baked; larger tiles keep flat attributes.
    static constexpr std::uint32_t max_resolution = 2049;

    struct Target {
        rhi::GpuImage  image; // RGBA8, written by the bake (TRANSFER_SRC for tests)
        rhi::ImageView view;
    };
    // R32F height views (SHADER_READ_ONLY_OPTIMAL, resolution² texels each)
    // of a tile and its neighbours, row-major from tile (-1, -1): index
    // (dz + 1) * 3 + (dx + 1), [4] = the tile. Tiles share their edge texel.
    // VK_NULL_HANDLE = not loaded. [4] is required.
    using Neighbourhood = std::array<VkImageView, 9>;

    // Texels gathered around a tile: sweeps + 3 (exact agreement on shared
    // edges), at most resolution - 1 (one neighbour's extent).
    [[nodiscard]] static std::uint32_t apron_for(std::uint32_t sweeps, std::uint32_t resolution);

    // Creates a tile's attribute image and queues its bake (texels
    // `metres_per_texel` apart). The caller owns the image and must cancel()
    // it before destroying it while a bake is still queued; the views must
    // stay alive until the bake has been recorded and run.
    [[nodiscard]] std::expected<Target, core::Error>
    schedule(const Neighbourhood& heights, std::uint32_t resolution, float metres_per_texel,
             std::uint32_t sweeps);

    // Queues a new bake of an image schedule() made (with the same
    // resolution; `view` is its Target::view), replacing a queued one. The
    // bake waits for earlier reads of the image (frames in flight) before
    // overwriting it.
    [[nodiscard]] std::expected<void, core::Error>
    rebake(VkImage image, VkImageView view, const Neighbourhood& heights,
           std::uint32_t resolution, float metres_per_texel, std::uint32_t sweeps);

    // Drops the queued bake of `image` (no-op when none is queued).
    void cancel(VkImage image);

    [[nodiscard]] bool pending() const { return !queued_.empty(); }

    // Records every queued bake into `cmd` (compute, outside rendering).
    void record(VkCommandBuffer cmd);

    // Frees the scratch of bakes recorded a few frames ago (once a frame).
    void tick();

    [[nodiscard]] bool valid() const { return device_ != nullptr; }

private:
    enum Kernel : std::uint8_t { gather, weights, flow_init, flow_step, finalize, kernel_count };
    struct Bake {
        VkImage               image = VK_NULL_HANDLE;
        std::uint32_t         resolution = 0;
        float                 metres = 0.0F;
        std::uint32_t         sweeps = 0;
        std::uint32_t         apron = 0;
        std::uint32_t         present = 0; // neighbour mask (bit 4: the tile)
        rhi::GpuBuffer        pad;
        rhi::GpuBuffer        flow;
        rhi::GpuBuffer        wsum;
        rhi::DescriptorBuffer set;
        int                   frames_left = 3;
    };

    const rhi::Device*             device_ = nullptr;
    rhi::GpuAllocator*             allocator_ = nullptr;
    rhi::DescriptorBufferFunctions fns_{};
    rhi::DescriptorSetLayout       layout_;
    std::vector<std::uint32_t>     slots_; // g_n0..g_n8, g_pad, g_flow, g_wsum, g_out
    rhi::ManagedPipeline           pipelines_[kernel_count];
    std::vector<Bake>              queued_;
    std::vector<Bake>              recorded_;

    [[nodiscard]] std::expected<void, core::Error>
    queue(VkImage image, VkImageView out_view, const Neighbourhood& heights,
          std::uint32_t resolution, float metres, std::uint32_t sweeps);
};

} // namespace engine::renderer
