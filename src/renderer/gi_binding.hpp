#pragma once

// Binds the frame's radiance cache (R15, RadianceCacheView) to a pass that
// reads it through lib/gi_lookup.slang (R15.2: transparents, the ocean
// surface, precipitation, froxel fog, particles): the probe-volume
// constants and the cache's images, or zeroed constants (blend.y = 0: the
// lookups cover nothing and return the caller's fallback) and stand-in
// views when the frame has no cache. Renderer-internal.

#include <cstdint>
#include <expected>
#include <memory>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/radiance_cache.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
}

namespace engine::renderer::detail {

// Where a shader takes the cache: binding indices (or reflected slots).
// k_gi_unbound skips one (media read only the constants and the ambient).
inline constexpr std::uint32_t k_gi_unbound = 0xffffffffU;
struct GiSlots {
    std::uint32_t volume = k_gi_unbound;     // ConstantBuffer<ProbeVolumeConstants>
    std::uint32_t irradiance = k_gi_unbound; // Texture2D
    std::uint32_t visibility = k_gi_unbound; // Texture2D
    std::uint32_t probe_data = k_gi_unbound; // Texture2D
    std::uint32_t ambient = k_gi_unbound;    // Texture2D
};

class GiBinding {
public:
    [[nodiscard]] static std::expected<std::shared_ptr<GiBinding>, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator);

    // Declares the cache's images (those `slots` binds) as `usage` reads of
    // `pass`; nothing without a cache.
    static void declare(rhi::RenderGraph::PassBuilder& pass, const RadianceCacheView& gi,
                        const GiSlots& slots, rhi::ResourceUsage usage);

    // Writes the descriptors at execute time (the images' views resolve
    // then).
    void write(rhi::DescriptorBuffer& set, const GiSlots& slots, const RadianceCacheView& gi,
               const rhi::PassContext& ctx) const;

private:
    const rhi::Device* device_ = nullptr; // non-owning
    rhi::GpuBuffer     off_;              // zeroed ProbeVolumeConstants
    IblMaps            stand_in_;         // its BRDF LUT stands in for the images
};

} // namespace engine::renderer::detail
