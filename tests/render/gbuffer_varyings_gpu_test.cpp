// The GBuffer and pick pipelines declare only the varyings their fragment
// entry point reads (#512). A vertex output no fragment input consumes is
// reported by the validation layer as WARNING-Shader-OutputNotConsumed when
// the pipeline is created; the shared fixture only fails a test on errors, so
// this one runs its own validated device and fails on any message at all
// while the pipelines are built: the built-in program's six alpha-mode /
// crossfade variants, its four relief variants (prewarm_relief) and its six
// pick twins (prepare_pick).

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace rhi = engine::rhi;
namespace renderer = engine::renderer;

[[nodiscard]] bool validation_layer_installed() {
    std::uint32_t count = 0;
    if (vkEnumerateInstanceLayerProperties(&count, nullptr) != VK_SUCCESS) return false;
    std::vector<VkLayerProperties> layers(count);
    vkEnumerateInstanceLayerProperties(&count, layers.data());
    for (const VkLayerProperties& layer : layers) {
        if (std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0) return true;
    }
    return false;
}

TEST(GpuGBufferVaryings, PipelinesCreateWithoutValidationMessages) {
    QUAT_REQUIRE_GPU(g);
    (void)g;
    // Jobs without the layer (the no-editor build) skip, as the other tests
    // that make their own validated device do; the validated jobs run it.
    if (!validation_layer_installed()) {
        GTEST_SKIP() << "VK_LAYER_KHRONOS_validation is not installed";
    }

    // Messages are recorded only while the pipelines are built: device and
    // loader start-up chatter (an absent layer cache file, say) is not ours.
    bool recording = false;
    std::vector<std::string> messages;
    auto device = rhi::Device::create({
        .enable_validation = true,
        .application_name = "engine_tests_gbuffer_varyings",
        .on_debug_message =
            [&](rhi::DebugMessageSeverity, std::string_view message) {
                if (recording) messages.emplace_back(message);
            },
    });
    ASSERT_OK(device);
    auto allocator = rhi::GpuAllocator::create(*device);
    ASSERT_OK(allocator);
    auto cache = rhi::PipelineCache::create(*device);
    ASSERT_OK(cache);
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.queueFamilyIndex = device->queue_families().graphics;
    VkCommandPool pool = VK_NULL_HANDLE;
    ASSERT_EQ(vkCreateCommandPool(device->handle(), &pool_info, nullptr, &pool), VK_SUCCESS);
    const rhi::TransferContext transfer{device->handle(), pool, device->graphics_queue(),
                                        device->max_sampler_anisotropy(), device->texture_caps()};

    {
        recording = true;
        auto pass = renderer::MeshPass::create(*device, *allocator, *cache, transfer,
                                               QUAT_COOKED_SHADER_DIR);
        ASSERT_OK(pass);
        ASSERT_OK(pass->prewarm_relief());
        ASSERT_OK(pass->prepare_pick());
        recording = false;
        vkDeviceWaitIdle(device->handle());
    }
    vkDestroyCommandPool(device->handle(), pool, nullptr);

    for (const std::string& message : messages) ADD_FAILURE() << message;
    EXPECT_TRUE(messages.empty())
        << messages.size() << " validation message(s) while creating the GBuffer and pick pipelines";
}

} // namespace
