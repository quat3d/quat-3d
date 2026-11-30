#pragma once

// Blocking read-back of a whole image level (2D or 3D, layer 0; `extent` is
// that level's) that a pass left idle in SHADER_READ_ONLY_OPTIMAL; the
// layout is restored afterwards.
// For volumes (cloud noise, the aerial perspective and fog froxels) that
// render_readback.hpp's layered 2D reader cannot copy.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace quat::test {

[[nodiscard]] inline std::expected<std::vector<std::byte>, engine::core::Error>
read_image_bytes(GpuContext& g, VkImage image, VkExtent3D extent, std::uint32_t texel_bytes,
                 std::uint32_t mip = 0) {
    const VkDeviceSize size = static_cast<VkDeviceSize>(extent.width) * extent.height *
                              extent.depth * texel_bytes;
    auto rb = host_readback_buffer(g.allocator, size);
    if (!rb) return std::unexpected(rb.error());
    const VkBuffer dst = rb->handle();
    auto done = submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        VkImageMemoryBarrier2 b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, 0, 1};
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 0, 1};
        region.imageExtent = extent;
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        std::swap(b.oldLayout, b.newLayout);
        b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        vkCmdPipelineBarrier2(cmd, &dep);
        transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = rb->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    std::vector<std::byte> out(static_cast<std::size_t>(size));
    std::memcpy(out.data(), rb->mapped(), out.size());
    return out;
}

// An RGBA16F image (2D or 3D) as floats, x fastest, then y, then z.
[[nodiscard]] inline std::expected<std::vector<glm::vec4>, engine::core::Error>
read_rgba16f_volume(GpuContext& g, VkImage image, VkExtent3D extent) {
    auto bytes = read_image_bytes(g, image, extent, 8);
    if (!bytes) return std::unexpected(bytes.error());
    std::vector<glm::vec4> out(bytes->size() / 8);
    for (std::size_t i = 0; i < out.size(); ++i) {
        std::uint16_t h[4];
        std::memcpy(h, bytes->data() + i * 8, 8);
        out[i] = {glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1]),
                  glm::unpackHalf1x16(h[2]), glm::unpackHalf1x16(h[3])};
    }
    return out;
}

} // namespace quat::test
