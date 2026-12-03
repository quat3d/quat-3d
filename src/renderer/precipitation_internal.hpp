#pragma once

// Private to precipitation_pass.cpp (creation, frame constants, simulation)
// and precipitation_draw.cpp (the draw pass): the pass state.

#include <cstdint>
#include <memory>
#include <vector>

#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/precipitation_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "gi_binding.hpp"

namespace engine::renderer {

// Mirrors precipitation_draw.slang PushConstants (16 bytes).
struct PrecipitationDrawPush {
    std::uint32_t layer = 0;
    std::uint32_t count = 0;
    float         flash = 0.0F;
    std::uint32_t pad = 0;
};

// precipitation_sim.slang's resources, in request order.
enum PrecipSimSlot : std::uint8_t { ps_frame, ps_particles, ps_wind, ps_occlusion, ps_sampler };
// precipitation_draw.slang's resources, in request order.
enum PrecipDrawSlot : std::uint8_t { pd_frame, pd_particles, pd_bolt, pd_occlusion, pd_depth,
                                     pd_irradiance, pd_sampler, pd_cluster_params,
                                     pd_lights, pd_cluster_grid, pd_cluster_indices,
                                     pd_gi_volume, pd_gi_irradiance, pd_gi_visibility,
                                     pd_gi_probe_data };

struct PrecipitationSlot {
    rhi::GpuBuffer        frame; // host-visible PrecipitationFrameGpu
    rhi::GpuBuffer        bolt;  // host-visible BoltSegmentGpu[k_bolt_max_segments]
    rhi::DescriptorBuffer sim_set;
    rhi::DescriptorBuffer draw_set;
};

// Heap-held so the descriptor buffers' pointers to the layouts stay valid
// when the pass moves.
struct PrecipitationPass::State {
    const rhi::Device*             device = nullptr;
    rhi::GpuAllocator*             allocator = nullptr;
    rhi::DescriptorBufferFunctions fns{};

    rhi::DescriptorSetLayout            sim_layout;
    rhi::DescriptorSetLayout            draw_layout;
    std::vector<rhi::DescriptorBinding> sim_slots;
    std::vector<rhi::DescriptorBinding> draw_slots;

    rhi::ManagedPipeline init;
    rhi::ManagedPipeline simulate;
    rhi::ManagedPipeline far_layer;
    rhi::ManagedPipeline bolt;
    rhi::ManagedPipeline particles;
    rhi::ManagedPipeline splashes;

    rhi::GpuBuffer     particle_buffer; // weather::PrecipitationParticle[k_precipitation_capacity]
    bool               initialised = false;
    rhi::Sampler       sampler;         // linear, clamp
    IblMaps            fallback_ibl;
    EmptyLightClusters empty_lights;
    std::shared_ptr<detail::GiBinding> gi; // R15.2: the radiance cache (created on the first draw)
    std::uint32_t      frame_index = 0;

    std::vector<PrecipitationSlot> slots;
};

// Declares the draw pass (precipitation_draw.cpp) and returns its reactive
// mask (invalid when nothing is drawn). `particles` is the buffer's graph
// handle, `occlusion` the map to read (always valid here: a stand-in when
// the frame has none).
[[nodiscard]] std::expected<rhi::ResourceHandle, core::Error>
declare_precipitation_draw(PrecipitationPass::State& state, PrecipitationSlot& slot,
                           rhi::RenderGraph& graph, const PrecipitationFrame& frame,
                           const PrecipitationTargets& targets, rhi::ResourceHandle particles,
                           rhi::ResourceHandle occlusion, std::uint32_t bolt_segments);

} // namespace engine::renderer
