#pragma once

// Binds the frame's sun shadows (ShadowPass output, CascadedShadows) to a
// pass that reads them through lib/csm.slang's csm_sun_visibility: the
// cascade depth array, the translucent casters' transmittance array, the
// cascades buffer, and the comparison + point samplers the lookup takes. A
// frame without shadows (or without translucent casters) gets 1x1 stand-ins
// the shader never reads (mode 0, or below 2). One instance per consuming
// pass (the lighting pass, the forward transparent pass: issue #487), each
// with stand-ins of its own, as the fog pass keeps. Renderer-internal.

#include <cstdint>
#include <expected>
#include <memory>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/shadow_ao_settings.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
}

namespace engine::renderer::detail {

// Where a shader takes the shadows: binding indices (or reflected slots).
struct CsmSlots {
    std::uint32_t shadow_map = 0;     // Texture2DArray
    std::uint32_t transmittance = 0;  // Texture2DArray
    std::uint32_t comparison = 0;     // SamplerComparisonState
    std::uint32_t point = 0;          // SamplerState
    std::uint32_t cascades = 0;       // StructuredBuffer<CascadeData>
};

// One frame's resolved inputs (stand-ins where the frame has none).
struct CsmFrame {
    rhi::ResourceHandle shadow_map;
    rhi::ResourceHandle transmittance;
    rhi::ResourceHandle cascades; // invalid for the stand-in buffer
    VkDeviceAddress     cascades_address = 0;
    // 0 unshadowed, 1 cascaded shadows, 2 plus the translucent casters' tint
    // (the `mode` of csm_sun_visibility).
    float               mode = 0.0F;
};

class CsmBinding {
public:
    [[nodiscard]] static std::expected<std::shared_ptr<CsmBinding>, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator);

    // Imports the stand-ins into `graph` where `shadows` lacks a part.
    [[nodiscard]] CsmFrame prepare(rhi::RenderGraph& graph, const CascadedShadows& shadows) const;

    // The mode a frame's shadows give (without resolving them).
    [[nodiscard]] static float mode_of(const CascadedShadows& shadows);

    // The `filter` of csm_sun_visibility for `settings` (sanitized): PCF
    // radius, tan(the sun's angular size), normal bias, depth bias.
    [[nodiscard]] static glm::vec4 filter_of(const CsmSettings& settings);

    // The filter noise offset of frame `frame_index`: a different
    // interleaved-gradient pattern each frame (the 5.588238 step of Jimenez
    // 2014), for TAA to accumulate.
    [[nodiscard]] static float noise_offset(std::uint32_t frame_index);

    // Declares the reads of `pass`: the images as `image_usage`, the cascades
    // buffer as `buffer_usage` (stand-ins need no declaration).
    static void declare(rhi::RenderGraph::PassBuilder& pass, const CsmFrame& frame,
                        rhi::ResourceUsage image_usage, rhi::ResourceUsage buffer_usage);

    // Writes the descriptors at execute time (the images' views resolve then).
    void write(rhi::DescriptorBuffer& set, const CsmSlots& slots, const CsmFrame& frame,
               const rhi::PassContext& ctx) const;

private:
    const rhi::Device* device_ = nullptr; // non-owning
    rhi::Sampler       comparison_; // hardware PCF taps
    rhi::Sampler       point_;      // PCSS blocker search, translucency taps
    // Bound when no cascaded shadows are supplied (never sampled then).
    rhi::GpuImage      shadow_;
    rhi::ImageView     shadow_view_;
    // Bound when the frame has no translucent shadow casters (never read).
    rhi::GpuImage      transmittance_;
    rhi::ImageView     transmittance_view_;
    rhi::GpuBuffer     cascades_;
};

} // namespace engine::renderer::detail
