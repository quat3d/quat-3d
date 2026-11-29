#pragma once

// A stand-in for the aerial perspective volume (R27.4 media tests). add():
// every froxel holds the same (S rgb, T), so a pass drawing over the
// composite with this FrameMedia must turn its radiance L into L T + S
// (alpha surfaces) or L T (additive light), wherever it is drawn beyond the
// volume's first slice (~23 m). add_column_ramp(): S grows linearly with the
// screen's x (column i of the volume holds S_max (i + 0.5) / size, so its
// trilinear sample at screen u is S_max u), so a pass that reads the volume
// at the wrong screen position reads the wrong haze.

#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/aerial_perspective_pass.hpp"
#include "engine/renderer/media_frame.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/gpu_context.hpp"

namespace quat::test {

class ConstantMediaVolume {
public:
    [[nodiscard]] static std::expected<ConstantMediaVolume, engine::core::Error>
    create(GpuContext& g) {
        constexpr VkFormat format = VK_FORMAT_R16G16B16A16_SFLOAT;
        auto image = g.allocator.create_image_3d(
            format,
            {engine::renderer::aerial_perspective_size, engine::renderer::aerial_perspective_size,
             engine::renderer::aerial_perspective_slices},
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        if (!image) return std::unexpected(image.error());
        auto view = engine::rhi::create_image_view(g.device.handle(), image->handle(), format,
                                                   VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                                   VK_IMAGE_VIEW_TYPE_3D);
        if (!view) return std::unexpected(view.error());
        // The ramp's texels, uploaded through a host-visible buffer.
        constexpr std::uint32_t n = engine::renderer::aerial_perspective_size;
        constexpr std::uint32_t z = engine::renderer::aerial_perspective_slices;
        auto staging = g.allocator.create_buffer(
            static_cast<VkDeviceSize>(n) * n * z * 8, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!staging) return std::unexpected(staging.error());
        ConstantMediaVolume out;
        out.image_ = std::move(*image);
        out.view_ = std::move(*view);
        out.staging_ = std::move(*staging);
        return out;
    }

    // Imports the volume into `graph`, fills it with `value` (rgb S, a T)
    // and returns media holding only that aerial perspective term.
    [[nodiscard]] engine::renderer::FrameMedia add(engine::rhi::RenderGraph& graph,
                                                   const glm::vec4& value) {
        namespace rhi = engine::rhi;
        const rhi::ResourceHandle h = graph.import_image(
            "test_media_ap", image_.handle(), view_.handle(), VK_FORMAT_R16G16B16A16_SFLOAT,
            {engine::renderer::aerial_perspective_size, engine::renderer::aerial_perspective_size},
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        (void)graph.add_pass("test_media_fill", rhi::PassType::transfer)
            .writes(h, rhi::ResourceUsage::transfer_dst)
            .execute([h, value](rhi::PassContext& ctx) {
                const VkClearColorValue c{{value.r, value.g, value.b, value.a}};
                const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(ctx.cmd(), ctx.resolve(h).image,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &range);
            });
        engine::renderer::FrameMedia m;
        m.aerial_perspective = h;
        m.frame.flags = {1.0F, 0.0F, 0.0F, 0.0F};
        m.frame.scale = {0.0F, 1.0F, 1000.0F, 0.0F};
        return m;
    }

    // As add(), but S = s_max u at screen u (0..1 left to right), T = `t`.
    [[nodiscard]] engine::renderer::FrameMedia add_column_ramp(engine::rhi::RenderGraph& graph,
                                                               const glm::vec3& s_max, float t) {
        namespace rhi = engine::rhi;
        constexpr std::uint32_t n = engine::renderer::aerial_perspective_size;
        constexpr std::uint32_t z = engine::renderer::aerial_perspective_slices;
        std::vector<std::uint16_t> texels(static_cast<std::size_t>(n) * n * z * 4);
        for (std::uint32_t k = 0; k < z; ++k) {
            for (std::uint32_t y = 0; y < n; ++y) {
                for (std::uint32_t x = 0; x < n; ++x) {
                    const glm::vec3 sv = s_max * ((static_cast<float>(x) + 0.5F) / n);
                    const std::size_t i = ((static_cast<std::size_t>(k) * n + y) * n + x) * 4;
                    texels[i + 0] = glm::packHalf1x16(sv.r);
                    texels[i + 1] = glm::packHalf1x16(sv.g);
                    texels[i + 2] = glm::packHalf1x16(sv.b);
                    texels[i + 3] = glm::packHalf1x16(t);
                }
            }
        }
        std::memcpy(staging_.mapped(), texels.data(), texels.size() * sizeof(std::uint16_t));
        (void)staging_.flush(0, texels.size() * sizeof(std::uint16_t));
        const rhi::ResourceHandle h = graph.import_image(
            "test_media_ap", image_.handle(), view_.handle(), VK_FORMAT_R16G16B16A16_SFLOAT,
            {n, n}, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        const VkBuffer src = staging_.handle();
        (void)graph.add_pass("test_media_ramp", rhi::PassType::transfer)
            .writes(h, rhi::ResourceUsage::transfer_dst)
            .execute([h, src](rhi::PassContext& ctx) {
                VkBufferImageCopy region{};
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                region.imageExtent = {n, n, z};
                vkCmdCopyBufferToImage(ctx.cmd(), src, ctx.resolve(h).image,
                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            });
        engine::renderer::FrameMedia m;
        m.aerial_perspective = h;
        m.frame.flags = {1.0F, 0.0F, 0.0F, 0.0F};
        m.frame.scale = {0.0F, 1.0F, 1000.0F, 0.0F};
        return m;
    }

private:
    engine::rhi::GpuBuffer staging_;
    engine::rhi::GpuImage  image_;
    engine::rhi::ImageView view_;
};

} // namespace quat::test
