// Device::CreateInfo::synchronization_validation (#389): the validation
// layer's synchronization validation reports a missing barrier as a hazard,
// even on a driver that runs commands one after another (lavapipe), and a
// correct barrier silences it. `engine_tests --sync-validation` runs every GPU
// test this way.

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

using engine::rhi::DebugMessageSeverity;

[[nodiscard]] bool validation_layer_installed() {
    std::uint32_t count = 0;
    vkEnumerateInstanceLayerProperties(&count, nullptr);
    std::vector<VkLayerProperties> layers(count);
    vkEnumerateInstanceLayerProperties(&count, layers.data());
    for (const VkLayerProperties& layer : layers) {
        if (std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0) return true;
    }
    return false;
}

// Hazard messages received while recording two fills of one buffer, with no
// barrier between them or with one from `src_stage` (TRANSFER_WRITE) to
// ALL_TRANSFER.
std::vector<std::string> hazards_of_two_fills(bool sync_validation,
                                              VkPipelineStageFlags2 src_stage) {
    std::vector<std::string> hazards;
    auto device = engine::rhi::Device::create({
        .enable_validation = true,
        .synchronization_validation = sync_validation,
        .application_name = "engine_tests_sync_validation",
        .on_debug_message =
            [&hazards](DebugMessageSeverity, std::string_view message) {
                if (message.find("SYNC-HAZARD") != std::string_view::npos) {
                    hazards.emplace_back(message);
                }
            },
    });
    EXPECT_OK(device);
    if (!device) return hazards;
    {
        auto allocator = engine::rhi::GpuAllocator::create(*device);
        EXPECT_OK(allocator);
        if (!allocator) return hazards;
        auto buffer = allocator->create_buffer(256, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                               VMA_MEMORY_USAGE_AUTO);
        EXPECT_OK(buffer);
        if (!buffer) return hazards;
        const VkBuffer vk = buffer->handle();
        auto done = quat::test::submit_and_wait(*device, [&](VkCommandBuffer cmd) {
            vkCmdFillBuffer(cmd, vk, 0, VK_WHOLE_SIZE, 1);
            if (src_stage != VK_PIPELINE_STAGE_2_NONE) {
                VkMemoryBarrier2 mb{};
                mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
                mb.srcStageMask = src_stage;
                mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
                mb.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                VkDependencyInfo dep{};
                dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                dep.memoryBarrierCount = 1;
                dep.pMemoryBarriers = &mb;
                vkCmdPipelineBarrier2(cmd, &dep);
            }
            vkCmdFillBuffer(cmd, vk, 0, VK_WHOLE_SIZE, 2);
        });
        EXPECT_OK(done);
    }
    return hazards;
}

TEST(GpuSyncValidation, MissingBarrierIsAHazardOnlyWhenEnabled) {
    QUAT_REQUIRE_GPU(g);
    (void)g;
    if (!validation_layer_installed()) {
        GTEST_SKIP() << "VK_LAYER_KHRONOS_validation is not installed";
    }
    const std::vector<std::string> found = hazards_of_two_fills(true, VK_PIPELINE_STAGE_2_NONE);
    ASSERT_FALSE(found.empty()) << "write-after-write of two unsynchronised fills not reported";
    EXPECT_NE(found.front().find("SYNC-HAZARD-WRITE-AFTER-WRITE"), std::string::npos)
        << found.front();
    EXPECT_TRUE(hazards_of_two_fills(false, VK_PIPELINE_STAGE_2_NONE).empty());
}

TEST(GpuSyncValidation, TransferBarrierSilencesTheHazard) {
    QUAT_REQUIRE_GPU(g);
    (void)g;
    if (!validation_layer_installed()) {
        GTEST_SKIP() << "VK_LAYER_KHRONOS_validation is not installed";
    }
    const std::vector<std::string> found =
        hazards_of_two_fills(true, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT);
    EXPECT_TRUE(found.empty()) << found.front();
}

} // namespace
