#pragma once

// Binds the frame's participating media (FrameMedia, lib/media.slang) to a
// pass drawn over the atmospherics composite (R27.4: transparents,
// particles): the MediaFrame constants, the aerial perspective and froxel
// fog volumes (or a stand-in volume when a frame has none), and the
// transmittance LUT and IBL cube the analytic height fog reads (or black
// stand-ins). One instance per pass instance (frame slot): the constants
// are rewritten each frame. Renderer-internal.

#include <cstdint>
#include <expected>
#include <memory>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/media_frame.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "tracked_image.hpp"

namespace engine::rhi {
class Device;
}

namespace engine::renderer::detail {

// Where a shader takes the media: binding indices (or reflected slots).
struct MediaSlots {
    std::uint32_t frame = 0;         // ConstantBuffer<MediaFrame>
    std::uint32_t aerial = 0;        // Texture3D
    std::uint32_t fog = 0;           // Texture3D
    std::uint32_t transmittance = 0; // Texture2D
    std::uint32_t irradiance = 0;    // TextureCube
};

class MediaBinding {
public:
    [[nodiscard]] static std::expected<std::shared_ptr<MediaBinding>, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator);

    // This frame's handles: the media's volumes, or the stand-in imported
    // into `graph`. Uploads the constants (flags off when `media` has none).
    struct Frame {
        rhi::ResourceHandle aerial;
        rhi::ResourceHandle fog;
        VkImageView         transmittance = VK_NULL_HANDLE;
        VkImageView         irradiance = VK_NULL_HANDLE;
    };
    // `extent`: the consuming pass's render extent (MediaFrame.viewport, for
    // screen uv from SV_Position).
    [[nodiscard]] std::expected<Frame, core::Error> prepare(rhi::RenderGraph& graph,
                                                            const FrameMedia& media,
                                                            VkExtent2D extent);

    // Declares the volumes as `usage` reads of `pass`.
    static void declare(rhi::RenderGraph::PassBuilder& pass, const Frame& f,
                        rhi::ResourceUsage usage);

    // Writes the static descriptors (constants, LUT, cube) and, at execute
    // time, the volumes' views.
    void write_static(rhi::DescriptorBuffer& set, const MediaSlots& slots, const Frame& f) const;
    static void write_volumes(rhi::DescriptorBuffer& set, const MediaSlots& slots, const Frame& f,
                              const rhi::PassContext& ctx);

private:
    const rhi::Device* device_ = nullptr; // non-owning
    rhi::GpuBuffer     constants_;
    TrackedImage       stand_in_; // 1x1x2 RGBA16F, never read (flags off)
    IblMaps            black_;    // stand-in LUT and cube
};

} // namespace engine::renderer::detail
