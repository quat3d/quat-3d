#pragma once

// RainOcclusionPass — the rain-occlusion ("rain shadow") map (ROADMAP R13.2).
//
// Tatarchuk, "Artist-directable real-time rain rendering in city
// environments" (SIGGRAPH 2006 course; the ATI Toy Shop demo): the scene's
// depth rendered from above along the direction the rain falls, around the
// camera, tells every consumer what is under cover:
//   - PrecipitationPass respawns particles that fall below its first
//     surface (nothing falls under a roof, a tree or an overhang) and lands
//     its splashes on it;
//   - the lighting pass fades the wet, puddle and fresh-snow layers out
//     beneath it, so a character on a porch stays dry.
// The geometry (orthographic along the quantised fall direction, snapped to
// whole texels) is engine::weather::RainOcclusionFrame (rain_occlusion.hpp).
//
// Casters are the scene's shadow casters culled against the map's volume
// (every material as opaque: glass keeps rain out too) plus extra casters
// such as terrain (ShadowCaster: recorded with cascade 0 and this pass's
// one-cascade buffer, so the casters' own shadow pipelines draw here, and
// its graph reads declared on this pass). It
// reuses shadow.slang and the shadow map's depth format for that reason; its
// casters are culled on the CPU against the map, so the visible list
// shadow.slang reads (R9.4) is the identity.
// Re-rendered every frame: characters and other moving casters shelter too.
// Cost: one depth-only pass at 512² of the casters within ~70 m.

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/weather/rain_occlusion.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

struct RainOcclusionMap {
    rhi::ResourceHandle         depth{}; // shadow_map_format(device), resolution²
    weather::RainOcclusionFrame frame{};

    [[nodiscard]] bool valid() const { return depth.valid(); }
};

class RainOcclusionPass {
public:
    [[nodiscard]] static std::expected<RainOcclusionPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, std::uint32_t frames_in_flight);

    RainOcclusionPass() = default;
    RainOcclusionPass(RainOcclusionPass&&) noexcept = default;
    RainOcclusionPass& operator=(RainOcclusionPass&&) noexcept = default;
    RainOcclusionPass(const RainOcclusionPass&) = delete;
    RainOcclusionPass& operator=(const RainOcclusionPass&) = delete;

    [[nodiscard]] bool valid() const { return pipeline_.handle() != VK_NULL_HANDLE; }

    // The map's view-projection for `frame` (cull casters against it).
    [[nodiscard]] static glm::mat4 cull_view_proj(const weather::RainOcclusionFrame& frame) {
        return frame.view_proj();
    }

    // Declares the map's depth pass for `frame` into `graph`. `casters` are
    // uploaded into the slot's instance buffer (the slot's previous frame
    // must have completed).
    [[nodiscard]] std::expected<RainOcclusionMap, core::Error>
    add_to_graph(rhi::RenderGraph& graph, std::uint32_t slot,
                 const weather::RainOcclusionFrame& frame, const InstancedDrawList& casters,
                 std::span<const ShadowCaster> extra_casters = {});

private:
    struct Draw {
        VkBuffer                        vertex_buffer = VK_NULL_HANDLE;
        VkBuffer                        index_buffer = VK_NULL_HANDLE;
        std::span<const asset::SubMesh> submeshes{};
        std::uint32_t                   first_instance = 0;
        std::uint32_t                   instance_count = 0;
    };
    struct Slot {
        rhi::GpuBuffer              cascades; // host-visible GpuCascades (cascade 0 only)
        InstanceBuffer              instances;
        rhi::GpuBuffer              visible;  // host-visible identity list (VisibleInstance[])
        std::uint32_t               visible_capacity = 0;
        VkDeviceAddress             instance_address = 0;
        std::vector<Draw>           draws;
        std::vector<ShadowCaster>   extra;
    };

    const rhi::Device*       device_ = nullptr;    // non-owning
    rhi::GpuAllocator*       allocator_ = nullptr; // non-owning
    rhi::DescriptorBufferFunctions fns_{};
    rhi::DescriptorSetLayout empty_layout_;        // a descriptor-buffer pipeline (see ShadowPass)
    rhi::ManagedPipeline     pipeline_;
    VkFormat                 format_ = VK_FORMAT_UNDEFINED;
    std::vector<Slot>        slots_;
};

} // namespace engine::renderer
