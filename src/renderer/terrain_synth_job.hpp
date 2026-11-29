#pragma once

// TerrainSynthPass internals shared by its translation units
// (terrain_synth_pass.cpp, terrain_synth_edits.cpp): a synthesis job and the
// pass state. Private to the renderer.

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/renderer/terrain_edit_pass.hpp"
#include "engine/renderer/terrain_synth_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/talus_relax.hpp"
#include "terrain_synth_layout.hpp"

namespace engine::renderer {

// ---------------------------------------------------------------------------
// Job / State
// ---------------------------------------------------------------------------
// A job's erosion is a list of units, recorded in order and sliced across
// frames: `steps` simulation steps, then (talus relaxation on) relax_load and
// the ops of terrain::talus_schedule.
struct TerrainSynthPass::Job {
    std::uint64_t          id = 0;
    terrain::TerrainParams params{};
    std::uint32_t          res = 0;
    std::uint32_t          steps = 0;     // erosion steps in total
    terrain::TalusPyramid  pyramid;       // talus relaxation layout of g_relax
    std::vector<terrain::TalusOp> talus;  // its ops; empty: no relaxation
    std::uint32_t          next_unit = 0; // first unit not yet recorded
    bool                   initialised = false;

    VkDevice device = VK_NULL_HANDLE;
    VkEvent  done = VK_NULL_HANDLE; // set by the GPU after the readback copy

    rhi::GpuBuffer        uniforms; // host-visible SynthUniforms
    rhi::GpuBuffer        perm;     // host-visible uint[512]
    rhi::GpuBuffer        height, water, sediment, flux, flow, out, relax;
    rhi::GpuBuffer        readback; // host-visible float[n] (x3 with edits: + base, paint)
    rhi::GpuImage         image;
    rhi::DescriptorBuffer descriptor;

    // Terrain edits (G19.1), applied after the last erosion slice.
    EditRequest                            edit_request;
    std::optional<TerrainEditPass::Target> edit;  // null: no stamps reach the tile
    rhi::GpuImage                          paint; // RGBA8, with `edit`

    Job() = default;
    Job(const Job&) = delete;
    Job& operator=(const Job&) = delete;
    ~Job() {
        if (done != VK_NULL_HANDLE) vkDestroyEvent(device, done, nullptr);
    }

    [[nodiscard]] std::size_t texels() const { return static_cast<std::size_t>(res) * res; }
    [[nodiscard]] bool relaxes() const { return !talus.empty(); }
    [[nodiscard]] std::uint32_t units() const {
        return steps + (relaxes() ? 1 + static_cast<std::uint32_t>(talus.size()) : 0);
    }
    // Texel-steps a unit costs against the per-frame budget (a relaxation
    // dispatch counts as a whole step over its level: conservative).
    [[nodiscard]] std::uint64_t cost(std::uint32_t unit) const {
        if (unit <= steps) return texels(); // a simulation step, or relax_load
        const std::uint64_t r = talus[unit - steps - 1].resolution;
        return r * r;
    }
    [[nodiscard]] VkDeviceSize relax_bytes() const {
        return std::max<VkDeviceSize>(pyramid.floats, 1) * sizeof(float);
    }
};

struct TerrainSynthPass::State {
    const rhi::Device*                    device = nullptr;
    rhi::GpuAllocator*                    allocator = nullptr;
    rhi::DescriptorBufferFunctions        fns{};
    rhi::DescriptorSetLayout              layout;
    std::array<std::uint32_t, terrain_synth::r_count> slots{}; // binding of each Resource (reflected)
    std::array<rhi::ManagedPipeline, terrain_synth::k_count> pipelines; // hot-reloadable (R2)
    TerrainEditPass                       edit; // invalid: edits stay on the CPU
    VkDeviceSize                          max_storage_range = 0;

    std::uint64_t cell_budget = default_cell_budget;
    std::uint64_t next_id = 1;

    std::deque<std::unique_ptr<Job>>  queued;
    std::unique_ptr<Job>              active;   // started; slices being recorded
    std::vector<std::unique_ptr<Job>> awaiting; // fully recorded; readback pending
    std::vector<std::unique_ptr<Job>> failed;   // could not start
    std::vector<std::pair<int, std::unique_ptr<Job>>> retired;

    [[nodiscard]] std::expected<void, core::Error> start(Job& job);

    // Terrain edits (G19.1, terrain_synth_edits.cpp).
    // In start(): the edit resources and paint image when stamps reach the
    // job's tile (`out` is its heights buffer of `scalar` bytes).
    [[nodiscard]] std::expected<void, core::Error> start_edits(Job& job, VkDeviceSize scalar) const;
    // On the job's last slice, before the upload: the edit dispatches, then
    // the paint image's upload. Invalid handles when the job has no edits.
    struct EditHandles {
        rhi::ResourceHandle base;
        rhi::ResourceHandle paint;
        rhi::ResourceHandle paint_image;
    };
    [[nodiscard]] EditHandles add_edit_passes(rhi::RenderGraph& graph, Job* job,
                                              rhi::ResourceHandle out, VkDeviceSize scalar,
                                              VkExtent2D extent) const;
    // Inside the publish pass: the generated heights and the paint after the
    // edited heights in the readback buffer.
    static void copy_edit_readback(rhi::PassContext& ctx, const Job& job, const EditHandles& h,
                                   rhi::ResourceHandle readback, VkDeviceSize scalar);
    // In collect(): base heights, paint and edit cells into `map`, the paint
    // image into `paint`.
    static void unpack_edits(Job& job, terrain::Heightmap& map, rhi::GpuImage& paint);
    void record_slice(VkCommandBuffer cmd, Job& job, bool init, std::uint32_t first_unit,
                      std::uint32_t unit_count, bool finalize) const;
};

} // namespace engine::renderer
