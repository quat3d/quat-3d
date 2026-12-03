#pragma once

// DebugLinePass — debug overlay lines over the final LDR image (issue #277).
//
// Draws world-space segments (scene::collect_debug_lines: colliders, the
// navmesh, skeleton bones, patrol routes) into the tonemapped image the
// editor viewport shows and screenshots capture, depth-tested against the
// scene depth with hidden parts drawn faintly. debug_lines.slang has the
// details. One instance per frame slot: the segment buffer is written on the
// CPU each frame and read by that slot's submission.

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
}

namespace engine::renderer {

// One segment as the shader reads it (debug_lines.slang Segment). `rgba`
// packs 8-bit display-encoded (sRGB) channels as r | g << 8 | b << 16 | a << 24.
struct DebugLine {
    glm::vec3     a{0.0F};
    std::uint32_t rgba = 0;
    glm::vec3     b{0.0F};
    float         pad = 0.0F;
};
static_assert(sizeof(DebugLine) == 32, "must match debug_lines.slang Segment");

struct DebugLineFrame {
    glm::mat4  view_proj{1.0F};  // world -> clip, unjittered
    glm::mat4  projection{1.0F}; // the camera projection (depth linearisation)
    VkExtent2D output_extent{0, 0}; // the target's
    VkExtent2D depth_extent{0, 0};  // the scene depth's (render extent)
    float      half_width_px = 1.0F;
    float      feather_px = 1.0F;
    float      hidden_alpha = 0.3F; // opacity of segments behind geometry
};

class DebugLinePass {
public:
    // The most segments one frame draws (8 MiB of segment data).
    static constexpr std::uint32_t k_max_lines = 262'144;

    [[nodiscard]] static std::expected<DebugLinePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, VkFormat color_format);

    DebugLinePass() = default;
    DebugLinePass(DebugLinePass&&) noexcept = default;
    DebugLinePass& operator=(DebugLinePass&&) noexcept = default;
    DebugLinePass(const DebugLinePass&) = delete;
    DebugLinePass& operator=(const DebugLinePass&) = delete;

    [[nodiscard]] bool valid() const { return device_ != nullptr; }

    // Blends `lines` (at most k_max_lines; the rest are dropped) into
    // `target` (read-modify-write colour attachment), reading `depth` as a
    // sampled image. Adds no pass for an empty list. The segment and
    // constant buffers hold this call's values until the next call (one
    // call per graph execution of this frame slot).
    [[nodiscard]] std::expected<void, core::Error>
    add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle target, rhi::ResourceHandle depth,
                 std::span<const DebugLine> lines, const DebugLineFrame& frame);

private:
    [[nodiscard]] std::expected<void, core::Error> ensure_capacity(std::uint32_t lines);

    const rhi::Device* device_ = nullptr;
    rhi::GpuAllocator* allocator_ = nullptr;

    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout       layout_;
    std::vector<std::uint32_t>     slots_; // binding of each reflected resource
    rhi::ManagedPipeline           pipeline_;

    rhi::GpuBuffer  constants_; // DebugLineFrameGpu, host-visible
    rhi::GpuBuffer  lines_;     // DebugLine[capacity_], host-visible
    std::uint32_t   capacity_ = 0;
    VkDeviceAddress constants_address_ = 0;
    VkDeviceAddress lines_address_ = 0;

    rhi::DescriptorBuffer descriptor_; // rebuilt each add_to_graph call
};

} // namespace engine::renderer
