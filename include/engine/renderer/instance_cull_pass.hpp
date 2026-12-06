#pragma once

// InstanceCuller — the GPU instance cull (ROADMAP R6 / R9.4) a draw pass runs
// over its instanced draw list before drawing it; the contract, the tests
// and the CPU reference are in instance_cull.hpp, the kernels in
// instance_cull.slang.
//
// Per frame the owning pass (GBuffer, shadow casters) calls add_to_graph()
// with its draw list, the instance array it uploaded and its views. That
// declares four graph passes: a counter reset (transfer), the cull
// (compute: test, LOD selection and history, bucket counts), the finalize
// (compute: bucket offsets, commands, draw counts) and the scatter
// (compute: visible entries), which leave per view a visible list
// ({instance index, fade}, each draw's solid and fading LOD buckets
// compacted into its range) and per draw and view the indexed indirect
// commands plus a draw count per half (solid, fading). The pass then
// declares its reads (declare_reads), pushes visible_address(view) to its
// vertex shaders (lib/instancing.slang reads
// instances[visible[InstanceIndex].index]) and records each draw with
// draw(): the solid half with its plain pipeline and, where the view
// crossfades, the fading half with the dithered one (R9.4.2,
// instance_lod.hpp).
//
// Devices without drawIndirectFirstInstance (none of the engine's targets,
// but the feature is optional) keep the direct draws: the views become
// keep-all, so every visible list is the draw's full range at LOD 0, and
// draw() issues vkCmdDrawIndexed. Without multiDrawIndirect one indirect call is
// recorded per submesh; without drawIndirectCount empty draws are recorded
// with zero instances instead of being skipped by the GPU.
//
// Owned per frame slot by its pass, like InstanceBuffer: rewriting the
// buffers while recording a frame never races the GPU.

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/instance_lod_history.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

// What one frame's cull reads besides the draw list.
struct InstanceCullInput {
    VkDeviceAddress instances = 0;       // the uploaded InstanceData array
    std::span<const CullViewGpu> views;  // at most max_cull_views
    glm::vec3 camera{0.0F};              // caster-distance origin
    // GpuCascades buffer for cascade views (graph handle + address); unset
    // when no view is a cascade.
    rhi::ResourceHandle cascades{};
    VkDeviceAddress     cascades_address = 0;
    // The camera receiving the shadows: cascade views then also cull casters
    // whose shadow cannot reach the slice they shade (cull_receiver()).
    const CullReceiver* receiver = nullptr;
    // Levels of detail (instance_lod.hpp). `history` (shared by the role's
    // frame slots; null = no hysteresis or crossfade) holds `lod_slots`
    // slots per view (LodSlots::capacity()); its frame counter replaces
    // `lod.frame`.
    CullLodInput        lod{};
    InstanceLodHistory* history = nullptr;
    std::uint32_t       lod_slots = 0;
};

// Which half of a draw's commands draw() records.
enum class CullHalf : std::uint8_t { solid = 0, fading = 1 };

class InstanceCuller {
public:
    [[nodiscard]] static std::expected<InstanceCuller, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    InstanceCuller() = default;
    InstanceCuller(InstanceCuller&&) noexcept = default;
    InstanceCuller& operator=(InstanceCuller&&) noexcept = default;
    InstanceCuller(const InstanceCuller&) = delete;
    InstanceCuller& operator=(const InstanceCuller&) = delete;

    // Declares this frame's cull of `list` (draw i of the list is cull draw
    // i; draws without a valid mesh get no commands). The list must be the
    // one whose instances were uploaded to `in.instances`; its GPU-sourced
    // draws (R14.4) read `list.gpu`, which the cull and declare_reads()
    // declare as read.
    [[nodiscard]] std::expected<void, core::Error>
    add_to_graph(rhi::RenderGraph& graph, const InstancedDrawList& list,
                 const InstanceCullInput& in);

    // The consuming pass's reads: visible lists (vertex), the list's GPU
    // instance array when it has one (vertex) and the commands / draw counts
    // (indirect).
    void declare_reads(rhi::RenderGraph::PassBuilder& pass) const;

    // Address of view `view`'s visible list (push it to the vertex shaders).
    [[nodiscard]] VkDeviceAddress visible_address(std::uint32_t view) const;

    // Records draw `draw` of the list for view `view` (vertex / index
    // buffers bound by the caller): its solid instances, or those fading
    // between two levels (for the dithered pipelines; nothing on the
    // direct fallback).
    void draw(VkCommandBuffer cmd, std::uint32_t view, std::uint32_t draw,
              CullHalf half = CullHalf::solid) const;
    // Whether draw `draw` can have fading instances (several levels, or a
    // caster distance to fade out over in shadow views).
    [[nodiscard]] bool may_fade(std::uint32_t draw) const;

    // True when draws are GPU-culled (indirect); false on the direct fallback.
    [[nodiscard]] bool indirect() const { return indirect_; }
    // True when the draws read the GPU-written draw count
    // (vkCmdDrawIndexedIndirectCount): the commands past each half's count
    // are never read, so finalize leaves them as they were. False draws every
    // command of a half, and finalize zeroes the unused ones.
    [[nodiscard]] bool uses_draw_count() const { return draw_count_; }
    [[nodiscard]] std::uint32_t view_count() const { return view_count_; }

    // This frame's outputs as graph resources (invalid when nothing is
    // culled), for tests and tools that read them back: visible lists
    // (view-major, 2 * instance_count() VisibleInstanceGpu entries per view;
    // draw d's at 2 * first_instance), bucket counts and offsets
    // ((view * draws + draw) * lod_bucket_count + bucket), indirect commands
    // (view-major, command_count() per view), draw counts ((view * draws +
    // draw) * 2 + half) and the LOD history (invalid without one).
    struct Outputs {
        rhi::ResourceHandle visible;
        rhi::ResourceHandle counts;
        rhi::ResourceHandle offsets;
        rhi::ResourceHandle commands;
        rhi::ResourceHandle draw_counts;
        rhi::ResourceHandle history;
    };
    [[nodiscard]] Outputs outputs() const {
        return {h_visible_, h_counts_, h_offsets_, h_commands_, h_draw_counts_, h_history_};
    }
    [[nodiscard]] std::uint32_t command_count() const { return command_count_; }
    [[nodiscard]] std::uint32_t instance_count() const { return instance_count_; }

private:
    struct Kernel {
        rhi::DescriptorSetLayout layout;
        rhi::ManagedPipeline     pipeline;
        rhi::DescriptorBuffer    set;
    };
    // Heap-held: a DescriptorBuffer points at its functions and layout, so
    // they must not move with the culler.
    struct Kernels {
        rhi::DescriptorBufferFunctions fns{};
        Kernel                         cull;
        Kernel                         scan;
        Kernel                         finalize;
        Kernel                         scatter;
    };
    struct DrawRecord {
        std::uint32_t first_command = 0;
        std::uint32_t command_count = 0; // both halves
        std::uint32_t first_instance = 0;
        std::uint32_t instance_count = 0;
        std::uint32_t lod_count = 1;
        bool          fades = false; // several levels, or a caster distance
    };

    [[nodiscard]] std::expected<void, core::Error>
    ensure(rhi::GpuBuffer& buffer, VkDeviceSize bytes, VkBufferUsageFlags usage, bool host);
    [[nodiscard]] std::expected<void, core::Error> upload_inputs(const InstancedDrawList& list,
                                                                 const InstanceCullInput& in);
    void write_sets(const InstanceCullInput& in, VkDeviceAddress history, VkDeviceSize history_bytes);

    const rhi::Device*             device_ = nullptr;    // non-owning
    rhi::GpuAllocator*             allocator_ = nullptr; // non-owning
    std::vector<std::uint32_t>     slots_; // reflected binding of each resource
    std::unique_ptr<Kernels>       kernels_;
    bool                           indirect_ = false;
    bool                           multi_draw_ = false;
    bool                           draw_count_ = false;

    // Host-written inputs.
    rhi::GpuBuffer params_;
    rhi::GpuBuffer draws_;
    rhi::GpuBuffer chunks_;
    rhi::GpuBuffer submeshes_;
    rhi::GpuBuffer no_cascades_; // bound when no view is a cascade
    rhi::GpuBuffer no_history_;  // bound without a LOD history
    rhi::GpuBuffer no_instances_; // bound for an absent instance array
    // GPU-written outputs.
    rhi::GpuBuffer counts_;
    rhi::GpuBuffer offsets_;
    rhi::GpuBuffer chunk_counts_; // per (chunk, view, bucket): survivors, then the chunk's first slot
    rhi::GpuBuffer decisions_;
    rhi::GpuBuffer visible_;
    rhi::GpuBuffer commands_;
    rhi::GpuBuffer draw_counts_;
    VkDeviceAddress visible_address_ = 0;

    std::vector<DrawRecord>   records_;
    std::uint32_t             view_count_ = 0;
    std::uint32_t             draw_count_total_ = 0;
    std::uint32_t             command_count_ = 0;
    std::uint32_t             instance_count_ = 0; // the list's instance slots
    std::uint32_t             list_instances_ = 0; // its CPU records
    GpuInstanceSource         gpu_{};              // its GPU records (R14.4)
    std::uint32_t             chunk_count_ = 0;
    std::uint32_t             groups_x_ = 0;
    std::uint32_t             history_frame_ = 0; // this frame's history counter (0: none)
    std::uint32_t             history_slots_ = 0; // history stride per view (0: none)
    rhi::ResourceHandle       h_counts_{};
    rhi::ResourceHandle       h_offsets_{};
    rhi::ResourceHandle       h_chunk_counts_{};
    rhi::ResourceHandle       h_decisions_{};
    rhi::ResourceHandle       h_history_{};
    rhi::ResourceHandle       h_visible_{};
    rhi::ResourceHandle       h_commands_{};
    rhi::ResourceHandle       h_draw_counts_{};
};

} // namespace engine::renderer
