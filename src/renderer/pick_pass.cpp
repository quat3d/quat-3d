// The pick pass's targets and readback — see engine/renderer/pick_pass.hpp.

#include "engine/renderer/pick_pass.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace engine::renderer {

namespace {

constexpr VkDeviceSize k_id_bytes = sizeof(std::uint32_t);
constexpr VkDeviceSize k_normal_bytes = sizeof(float) * 4;
constexpr VkDeviceSize k_depth_bytes = sizeof(float);

[[nodiscard]] VkDeviceSize texels(VkExtent2D e) {
    return static_cast<VkDeviceSize>(e.width) * e.height;
}

[[nodiscard]] constexpr VkDeviceSize align_up(VkDeviceSize v, VkDeviceSize to) { return (v + to - 1) / to * to; }

// Where each plane starts in the readback. vkCmdCopyImageToBuffer needs a
// bufferOffset that is a multiple of the format's texel size
// (VUID-vkCmdCopyImageToBuffer-srcImage-07975; 4 for depth), so each plane
// is aligned up to its own texel size after the one before it.
struct ReadbackLayout {
    VkDeviceSize id = 0;
    VkDeviceSize normal = 0;
    VkDeviceSize depth = 0;
    VkDeviceSize bytes = 0;
};

[[nodiscard]] ReadbackLayout readback_layout(VkExtent2D extent) {
    const VkDeviceSize n = texels(extent);
    ReadbackLayout l;
    l.id = 0;
    l.normal = align_up(l.id + n * k_id_bytes, k_normal_bytes);
    l.depth = align_up(l.normal + n * k_normal_bytes, k_depth_bytes);
    l.bytes = l.depth + n * k_depth_bytes;
    return l;
}

} // namespace

PickTargets add_pick_targets(rhi::RenderGraph& graph, VkExtent2D extent) {
    extent.width = std::clamp(extent.width, 1U, pick_max_extent);
    extent.height = std::clamp(extent.height, 1U, pick_max_extent);
    constexpr VkImageUsageFlags color = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                        VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    PickTargets t;
    t.extent = extent;
    t.id = graph.create_transient_image("pick_id", pick_id_format, extent, color);
    t.normal = graph.create_transient_image("pick_normal", pick_normal_format, extent, color);
    t.depth = graph.create_transient_image(
        "pick_depth", pick_depth_format, extent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    graph.add_pass("pick_clear", rhi::PassType::transfer)
        .writes(t.id, rhi::ResourceUsage::transfer_dst)
        .writes(t.normal, rhi::ResourceUsage::transfer_dst)
        .writes(t.depth, rhi::ResourceUsage::transfer_dst)
        .execute([t](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            const VkImageSubresourceRange color{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            const VkClearColorValue zero{};
            vkCmdClearColorImage(cmd, ctx.resolve(t.id).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &color);
            vkCmdClearColorImage(cmd, ctx.resolve(t.normal).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &color);
            const VkImageSubresourceRange depth{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            const VkClearDepthStencilValue far{1.0F, 0};
            vkCmdClearDepthStencilImage(cmd, ctx.resolve(t.depth).image,
                                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &far, 1, &depth);
        });
    return t;
}

VkDeviceSize pick_readback_bytes(VkExtent2D extent) {
    return readback_layout(extent).bytes;
}

void add_pick_readback(rhi::RenderGraph& graph, const PickTargets& t, VkBuffer buffer) {
    const rhi::ResourceHandle dst =
        graph.import_buffer("pick_readback", buffer, pick_readback_bytes(t.extent));
    graph.add_pass("pick_readback", rhi::PassType::transfer)
        .reads(t.id, rhi::ResourceUsage::transfer_src)
        .reads(t.normal, rhi::ResourceUsage::transfer_src)
        .reads(t.depth, rhi::ResourceUsage::transfer_src)
        .writes(dst, rhi::ResourceUsage::transfer_dst)
        .execute([t, buffer](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            const ReadbackLayout layout = readback_layout(t.extent);
            const auto copy = [&](rhi::ResourceHandle image, VkImageAspectFlags aspect,
                                  VkDeviceSize offset) {
                VkBufferImageCopy region{};
                region.bufferOffset = offset;
                region.imageSubresource = {aspect, 0, 0, 1};
                region.imageExtent = {t.extent.width, t.extent.height, 1};
                vkCmdCopyImageToBuffer(cmd, ctx.resolve(image).image,
                                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &region);
            };
            copy(t.id, VK_IMAGE_ASPECT_COLOR_BIT, layout.id);
            copy(t.normal, VK_IMAGE_ASPECT_COLOR_BIT, layout.normal);
            copy(t.depth, VK_IMAGE_ASPECT_DEPTH_BIT, layout.depth);
            // The host reads it after the frame's fence.
            VkBufferMemoryBarrier2 to_host{};
            to_host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            to_host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            to_host.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            to_host.buffer = buffer;
            to_host.size = VK_WHOLE_SIZE;
            VkDependencyInfo dep{};
            dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            dep.bufferMemoryBarrierCount = 1;
            dep.pBufferMemoryBarriers = &to_host;
            vkCmdPipelineBarrier2(cmd, &dep);
        });
}

PickTexel read_pick_texel(const void* mapped, VkExtent2D extent, std::uint32_t x,
                          std::uint32_t y) {
    PickTexel t;
    if (mapped == nullptr || x >= extent.width || y >= extent.height) return t;
    const auto* bytes = static_cast<const std::byte*>(mapped);
    const ReadbackLayout layout = readback_layout(extent);
    const VkDeviceSize i = static_cast<VkDeviceSize>(y) * extent.width + x;
    std::memcpy(&t.id, bytes + layout.id + i * k_id_bytes, sizeof(t.id));
    std::memcpy(&t.normal, bytes + layout.normal + i * k_normal_bytes, sizeof(t.normal));
    std::memcpy(&t.depth, bytes + layout.depth + i * k_depth_bytes, sizeof(t.depth));
    return t;
}

} // namespace engine::renderer
