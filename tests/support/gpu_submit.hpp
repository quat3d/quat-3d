#pragma once

// One-shot command recording for GPU tests: records `record(cmd)` into a
// transient command buffer on the graphics queue, submits it and waits.

#include <expected>
#include <string>
#include <utility>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/device.hpp"

namespace quat::test {

template <typename Record>
[[nodiscard]] std::expected<void, engine::core::Error>
submit_and_wait(const engine::rhi::Device& device, Record&& record) {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = device.queue_families().graphics;
    if (vkCreateCommandPool(device.handle(), &pool_info, nullptr, &pool) != VK_SUCCESS) {
        return std::unexpected(engine::core::Error{"test submit: vkCreateCommandPool failed"});
    }
    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    auto fail = [&](const char* what, VkResult result) {
        vkDestroyCommandPool(device.handle(), pool, nullptr);
        return std::unexpected(engine::core::Error{std::string("test submit: ") + what +
                                                   " failed (VkResult " +
                                                   std::to_string(static_cast<int>(result)) + ")"});
    };
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (const VkResult a = vkAllocateCommandBuffers(device.handle(), &alloc, &cmd); a != VK_SUCCESS) {
        return fail("vkAllocateCommandBuffers", a);
    }

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (const VkResult b = vkBeginCommandBuffer(cmd, &begin); b != VK_SUCCESS) {
        return fail("vkBeginCommandBuffer", b);
    }
    std::forward<Record>(record)(cmd);
    // MoltenVK reports encoding failures (e.g. a pipeline whose MSL did not
    // compile, after which its dispatches are skipped) here.
    if (const VkResult e = vkEndCommandBuffer(cmd); e != VK_SUCCESS) {
        return fail("vkEndCommandBuffer", e);
    }

    VkCommandBufferSubmitInfo cmd_info{};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmd_info.commandBuffer = cmd;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmd_info;
    VkResult r = vkQueueSubmit2(device.graphics_queue(), 1, &submit, VK_NULL_HANDLE);
    const char* stage = "vkQueueSubmit2";
    if (r == VK_SUCCESS) {
        // A lost device or a timed-out submission surfaces here; ignoring it
        // lets a test read back memory the GPU never wrote (all zeros).
        r = vkQueueWaitIdle(device.graphics_queue());
        stage = "vkQueueWaitIdle";
    }
    vkDestroyCommandPool(device.handle(), pool, nullptr);
    if (r != VK_SUCCESS) {
        return std::unexpected(engine::core::Error{std::string("test submit: ") + stage +
                                                   " failed (VkResult " +
                                                   std::to_string(static_cast<int>(r)) + ")"});
    }
    return {};
}

// Makes transfer writes (copies into host-visible read-back buffers) visible
// to the host once the submission has completed.
inline void transfer_to_host_barrier(VkCommandBuffer cmd) {
    VkMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

} // namespace quat::test
