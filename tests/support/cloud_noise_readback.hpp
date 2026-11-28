#pragma once

// Read-back of CloudNoisePass's baked textures (R13.4), for tests that
// compare GPU passes against the CPU reference on the device's own texels.

#include <cstdint>
#include <cstring>
#include <expected>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/cloud_noise.hpp"
#include "engine/renderer/cloud_noise_pass.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace quat::test {

// Blocking read-back of an RGBA8 image (2D or 3D) idle in SHADER_READ_ONLY.
[[nodiscard]] inline std::expected<std::vector<glm::u8vec4>, engine::core::Error>
read_rgba8(quat::test::GpuContext& g, VkImage image, VkExtent3D extent) {
    const VkDeviceSize size =
        static_cast<VkDeviceSize>(extent.width) * extent.height * extent.depth * 4;
    auto rb = quat::test::host_readback_buffer(g.allocator, size);
    if (!rb) return std::unexpected(rb.error());
    const VkBuffer dst = rb->handle();
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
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
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = extent;
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        std::swap(b.oldLayout, b.newLayout);
        b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        vkCmdPipelineBarrier2(cmd, &dep);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = rb->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    std::vector<glm::u8vec4> out(static_cast<std::size_t>(size / 4));
    std::memcpy(out.data(), rb->mapped(), static_cast<std::size_t>(size));
    return out;
}

// Every texture of `pass`, read back as a cloud_noise::Volumes.
[[nodiscard]] inline std::expected<engine::renderer::cloud_noise::Volumes, engine::core::Error>
read_back_noise(GpuContext& g, const engine::renderer::CloudNoisePass& pass) {
    namespace cn = engine::renderer::cloud_noise;
    cn::Volumes v;
    const std::uint32_t b = cn::k_base_size;
    const std::uint32_t d = cn::k_detail_size;
    auto base = read_rgba8(g, pass.base_image(), {b, b, b});
    if (!base) return std::unexpected(base.error());
    auto detail = read_rgba8(g, pass.detail_image(), {d, d, d});
    if (!detail) return std::unexpected(detail.error());
    auto curl = read_rgba8(g, pass.curl_image(), {cn::k_curl_size, cn::k_curl_size, 1});
    if (!curl) return std::unexpected(curl.error());
    auto weather = read_rgba8(g, pass.weather_image(), {cn::k_weather_size, cn::k_weather_size, 1});
    if (!weather) return std::unexpected(weather.error());
    v.base = std::move(*base);
    v.detail = std::move(*detail);
    v.curl = std::move(*curl);
    v.weather = std::move(*weather);
    return v;
}

} // namespace quat::test
