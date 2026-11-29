#pragma once

// A constant stand-in for the aerial perspective volume (R27.4 media tests):
// every froxel holds the same (S rgb, T), so a pass drawing over the
// composite with this FrameMedia must turn its radiance L into L T + S
// (alpha surfaces) or L T (additive light), wherever it is drawn beyond the
// volume's first slice (~23 m).

#include <expected>

#include <glm/glm.hpp>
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
        ConstantMediaVolume out;
        out.image_ = std::move(*image);
        out.view_ = std::move(*view);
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

private:
    engine::rhi::GpuImage  image_;
    engine::rhi::ImageView view_;
};

} // namespace quat::test
