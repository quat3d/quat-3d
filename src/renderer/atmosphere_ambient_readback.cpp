// AtmosphereAmbientReadback — see atmosphere_ambient_readback.hpp (#271).
#include "atmosphere_ambient_readback.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>

#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/rhi/device.hpp"

namespace engine::renderer {

namespace {

constexpr VkExtent2D k_trans = AtmospherePass::transmittance_extent;
constexpr VkExtent2D k_sky = AtmospherePass::sky_irradiance_extent;
constexpr VkDeviceSize k_trans_texels = static_cast<VkDeviceSize>(k_trans.width) * k_trans.height;
constexpr VkDeviceSize k_sky_texels = static_cast<VkDeviceSize>(k_sky.width) * k_sky.height;
constexpr VkDeviceSize k_trans_bytes = k_trans_texels * 8;  // RGBA16F
constexpr VkDeviceSize k_sky_bytes = k_sky_texels * 16;     // RGBA32F
constexpr VkImageLayout k_ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
constexpr VkImageLayout k_src = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

[[nodiscard]] VkImageMemoryBarrier2 layout_barrier(VkImage image, VkImageLayout from,
                                                   VkImageLayout to) {
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (to == k_src) {
        // After the bake's writes (and every sample since) to the copy.
        b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    } else {
        // Back to every later sample.
        b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b.srcAccessMask = 0;
        b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    }
    return b;
}

void image_barriers(VkCommandBuffer cmd, VkImage a, VkImage b, VkImageLayout from,
                    VkImageLayout to) {
    const VkImageMemoryBarrier2 barriers[] = {layout_barrier(a, from, to),
                                              layout_barrier(b, from, to)};
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 2;
    dep.pImageMemoryBarriers = barriers;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void copy_image(VkCommandBuffer cmd, VkImage image, VkExtent2D extent, VkBuffer dst,
                VkDeviceSize offset) {
    VkBufferImageCopy region{};
    region.bufferOffset = offset;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {extent.width, extent.height, 1};
    vkCmdCopyImageToBuffer(cmd, image, k_src, dst, 1, &region);
}

} // namespace

std::expected<AtmosphereAmbientReadback, core::Error>
AtmosphereAmbientReadback::create(const rhi::Device& device, rhi::GpuAllocator& allocator) {
    AtmosphereAmbientReadback out;
    auto buffer = allocator.create_buffer(
        k_trans_bytes + k_sky_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!buffer) return std::unexpected(buffer.error());
    out.buffer_ = std::move(*buffer);
    VkEventCreateInfo ei{};
    ei.sType = VK_STRUCTURE_TYPE_EVENT_CREATE_INFO;
    if (vkCreateEvent(device.handle(), &ei, nullptr, &out.done_) != VK_SUCCESS) {
        return std::unexpected(core::Error{"atmosphere ambient readback: vkCreateEvent failed"});
    }
    out.device_ = device.handle();
    return out;
}

AtmosphereAmbientReadback::AtmosphereAmbientReadback(AtmosphereAmbientReadback&& other) noexcept
    : device_(std::exchange(other.device_, VK_NULL_HANDLE)),
      buffer_(std::move(other.buffer_)),
      done_(std::exchange(other.done_, VK_NULL_HANDLE)),
      requested_(std::exchange(other.requested_, false)),
      pending_(std::exchange(other.pending_, false)) {}

AtmosphereAmbientReadback&
AtmosphereAmbientReadback::operator=(AtmosphereAmbientReadback&& other) noexcept {
    if (this != &other) {
        destroy();
        device_ = std::exchange(other.device_, VK_NULL_HANDLE);
        buffer_ = std::move(other.buffer_);
        done_ = std::exchange(other.done_, VK_NULL_HANDLE);
        requested_ = std::exchange(other.requested_, false);
        pending_ = std::exchange(other.pending_, false);
    }
    return *this;
}

AtmosphereAmbientReadback::~AtmosphereAmbientReadback() { destroy(); }

void AtmosphereAmbientReadback::destroy() {
    // The owner (AtmospherePass) is destroyed after the device is idle.
    if (done_ != VK_NULL_HANDLE) vkDestroyEvent(device_, done_, nullptr);
    done_ = VK_NULL_HANDLE;
}

void AtmosphereAmbientReadback::record(VkCommandBuffer cmd, VkImage transmittance,
                                       VkImage sky_irradiance) {
    if (done_ == VK_NULL_HANDLE || !wants_record()) return;
    // The host reset the event in poll() (or it was never set) and nothing
    // in flight signals it.
    image_barriers(cmd, transmittance, sky_irradiance, k_ro, k_src);
    copy_image(cmd, transmittance, k_trans, buffer_.handle(), 0);
    copy_image(cmd, sky_irradiance, k_sky, buffer_.handle(), k_trans_bytes);
    image_barriers(cmd, transmittance, sky_irradiance, k_src, k_ro);

    // Copy writes -> host reads (a barrier: an event's own dependency may not
    // name the host stage, VUID-vkCmdSetEvent2-dstStageMask-09392), then the
    // event once everything before it (the copies) is done.
    VkMemoryBarrier2 to_host{};
    to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    to_host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo visible{};
    visible.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    visible.memoryBarrierCount = 1;
    visible.pMemoryBarriers = &to_host;
    vkCmdPipelineBarrier2(cmd, &visible);

    VkMemoryBarrier2 all{};
    all.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    all.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkDependencyInfo signal{};
    signal.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    signal.memoryBarrierCount = 1;
    signal.pMemoryBarriers = &all;
    vkCmdSetEvent2(cmd, done_, &signal);
    requested_ = false;
    pending_ = true;
}

std::optional<photometry::AmbientTable> AtmosphereAmbientReadback::poll() {
    if (!pending_ || vkGetEventStatus(device_, done_) != VK_EVENT_SET) return std::nullopt;
    pending_ = false;
    (void)vkResetEvent(device_, done_);
    if (auto inv = buffer_.invalidate_mapped(); !inv) {
        requested_ = true; // copy again next frame
        return std::nullopt;
    }

    const auto* bytes = static_cast<const std::byte*>(buffer_.mapped());
    std::vector<glm::vec4> trans(k_trans_texels);
    for (std::size_t i = 0; i < trans.size(); ++i) {
        std::uint16_t h[4];
        std::memcpy(h, bytes + i * sizeof(h), sizeof(h));
        trans[i] = {glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1]),
                    glm::unpackHalf1x16(h[2]), glm::unpackHalf1x16(h[3])};
    }
    std::vector<glm::vec4> sky(k_sky_texels);
    std::memcpy(sky.data(), bytes + k_trans_bytes, k_sky_bytes);
    return photometry::cook_ambient_table(trans, sky);
}

} // namespace engine::renderer
