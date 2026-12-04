// create_image_view's `usage` argument restricts a view to the usages its
// format supports (VkImageViewUsageCreateInfo). The cloud noise images rely on
// it (#471): RGBA16 UNORM storage is optional, so their UNORM views are
// SAMPLED only, while STORAGE comes from the integer view format. Reverting
// those views to the image's full usage passes every other test on devices
// that do support RGBA16 UNORM storage (lavapipe, the CI GPUs), so this test
// uses a format no device stores to: R8G8B8A8_SRGB, mutable with
// R8G8B8A8_UINT (storage is mandatory there) under EXTENDED_USAGE. The
// validation layer rejects an SRGB view that inherits the image's STORAGE
// usage (VUID-VkImageViewCreateInfo-usage-02275) and accepts one restricted to
// SAMPLED, so a `usage` that stopped reaching VkImageViewUsageCreateInfo
// fails here on any device.

#include <array>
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

namespace {

namespace rhi = engine::rhi;

constexpr VkFormat k_sampled_format = VK_FORMAT_R8G8B8A8_SRGB;
constexpr VkFormat k_storage_format = VK_FORMAT_R8G8B8A8_UINT;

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

TEST(GpuImageViewUsage, ARestrictedViewDoesNotInheritAnUnsupportedUsage) {
    QUAT_REQUIRE_GPU(g);
    (void)g;
    if (!validation_layer_installed()) {
        GTEST_SKIP() << "VK_LAYER_KHRONOS_validation is not installed";
    }

    bool recording = false;
    std::vector<std::string> messages;
    auto device = rhi::Device::create({
        .enable_validation = true,
        .application_name = "engine_tests_image_view_usage",
        .on_debug_message =
            [&](rhi::DebugMessageSeverity, std::string_view message) {
                if (recording) messages.emplace_back(message);
            },
    });
    ASSERT_OK(device);

    // The premise: SRGB cannot be stored to, the integer format can.
    VkFormatProperties sampled_props{};
    vkGetPhysicalDeviceFormatProperties(device->physical_device(), k_sampled_format, &sampled_props);
    VkFormatProperties storage_props{};
    vkGetPhysicalDeviceFormatProperties(device->physical_device(), k_storage_format, &storage_props);
    if ((sampled_props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) != 0U ||
        (storage_props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) == 0U) {
        GTEST_SKIP() << "this device's storage support does not split the two formats";
    }

    auto allocator = rhi::GpuAllocator::create(*device);
    ASSERT_OK(allocator);
    const std::array<VkFormat, 2> view_formats{k_sampled_format, k_storage_format};
    auto image = allocator->create_image(
        k_sampled_format, {16, 16}, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, 1, 1,
        VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT, view_formats);
    ASSERT_OK(image);

    // Sampled-only: what the cloud noise's UNORM views do. No message.
    recording = true;
    {
        auto view = rhi::create_image_view(device->handle(), image->handle(), k_sampled_format,
                                           VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_2D, 0,
                                           0, 1, {}, VK_IMAGE_USAGE_SAMPLED_BIT);
        ASSERT_OK(view);
    }
    recording = false;
    for (const std::string& message : messages) ADD_FAILURE() << message;
    EXPECT_TRUE(messages.empty()) << "a SAMPLED-only view of the image drew validation messages";

    // The control: without `usage` the view inherits STORAGE, which SRGB
    // lacks, and the layer says so. Without this the test could not tell a
    // usage that reaches the driver from one that is dropped.
    messages.clear();
    recording = true;
    {
        auto view = rhi::create_image_view(device->handle(), image->handle(), k_sampled_format);
        (void)view;
    }
    recording = false;
    EXPECT_FALSE(messages.empty())
        << "the validation layer did not object to a view that inherits an unsupported usage";

    // The storage format's view, restricted to STORAGE, is valid.
    messages.clear();
    recording = true;
    {
        auto view = rhi::create_image_view(device->handle(), image->handle(), k_storage_format,
                                           VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_VIEW_TYPE_2D, 0,
                                           0, 1, {}, VK_IMAGE_USAGE_STORAGE_BIT);
        ASSERT_OK(view);
    }
    recording = false;
    for (const std::string& message : messages) ADD_FAILURE() << message;
    vkDeviceWaitIdle(device->handle());
}

} // namespace
