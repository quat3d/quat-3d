// Issue #234: the swapchain rebuild path a display move takes. On a
// VK_EXT_headless_surface (its extent is the swapchain's choice, so a 0x0
// window is a 0x0 surface): a rebuild at a new size hands the old swapchain
// over without idling the device, a 0x0 surface yields no swapchain (paused)
// and the next non-zero rebuild brings it back, and a lost surface is
// replaced through Device::recreate_surface after Swapchain::release. The
// validation layer must report nothing along the way.

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/core/log.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/swapchain.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

using engine::rhi::SwapchainStatus;

[[nodiscard]] bool headless_surface_available() {
    std::uint32_t count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> exts(count);
    vkEnumerateInstanceExtensionProperties(nullptr, &count, exts.data());
    for (const VkExtensionProperties& e : exts) {
        if (std::strcmp(e.extensionName, VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME) == 0) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::expected<VkSurfaceKHR, engine::core::Error> make_headless(VkInstance instance) {
    const auto create = reinterpret_cast<PFN_vkCreateHeadlessSurfaceEXT>(
        vkGetInstanceProcAddr(instance, "vkCreateHeadlessSurfaceEXT"));
    if (create == nullptr) {
        return std::unexpected(engine::core::Error{"no vkCreateHeadlessSurfaceEXT"});
    }
    VkHeadlessSurfaceCreateInfoEXT info{};
    info.sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (create(instance, &info, nullptr, &surface) != VK_SUCCESS) {
        return std::unexpected(engine::core::Error{"vkCreateHeadlessSurfaceEXT failed"});
    }
    return surface;
}

[[nodiscard]] bool same(VkExtent2D a, VkExtent2D b) {
    return a.width == b.width && a.height == b.height;
}

TEST(SwapchainZeroExtent, ZeroSurfaceHasNoArea) {
    VkSurfaceCapabilitiesKHR caps{};
    caps.maxImageExtent = {16384, 16384};
    caps.currentExtent = {0, 0}; // macOS: a layer with no drawable size mid-move
    EXPECT_TRUE(engine::rhi::surface_extent_is_zero(caps, {1280, 800}));
    caps.currentExtent = {1280, 0};
    EXPECT_TRUE(engine::rhi::surface_extent_is_zero(caps, {1280, 800}));
    caps.currentExtent = {1280, 800};
    EXPECT_FALSE(engine::rhi::surface_extent_is_zero(caps, {0, 0})); // the surface decides
    caps.currentExtent = {UINT32_MAX, UINT32_MAX}; // Wayland / headless: the window decides
    EXPECT_TRUE(engine::rhi::surface_extent_is_zero(caps, {0, 800}));
    EXPECT_FALSE(engine::rhi::surface_extent_is_zero(caps, {1280, 800}));
}

TEST(GpuSwapchainRebuild, SurfacelessDeviceCannotRecreateASurface) {
    QUAT_REQUIRE_GPU(g);
    EXPECT_ERR(g->device.recreate_surface());
}

TEST(GpuSwapchainRebuild, ZeroExtentPausesAndALostSurfaceIsReplaced) {
    QUAT_REQUIRE_GPU(g);
    if (!headless_surface_available()) {
        GTEST_SKIP() << "VK_EXT_headless_surface is not available";
    }
    const std::array<const char*, 2> instance_exts{VK_KHR_SURFACE_EXTENSION_NAME,
                                                   VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME};
    const std::uint64_t log_start = engine::core::log_ring().last_seq();
    int surfaces_made = 0;
    auto device = engine::rhi::Device::create({
        .instance_extensions = instance_exts,
        .enable_validation = true,
        .application_name = "engine_tests_display_move",
        .create_surface = [&surfaces_made](VkInstance instance) {
            ++surfaces_made;
            return make_headless(instance);
        },
    });
    ASSERT_OK(device);
    VkSurfaceCapabilitiesKHR caps{};
    ASSERT_EQ(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device->physical_device(),
                                                        device->surface(), &caps),
              VK_SUCCESS);
    if (caps.currentExtent.width != UINT32_MAX) {
        GTEST_SKIP() << "this driver's headless surface dictates its own extent";
    }

    auto swapchain = engine::rhi::Swapchain::create(*device, device->surface(), {128, 80});
    ASSERT_OK(swapchain);
    ASSERT_TRUE(swapchain->ready());

    // The window moved to a display of another density: a new size, the old
    // swapchain retired into the new one.
    auto rebuilt = swapchain->recreate({64, 40});
    ASSERT_OK(rebuilt);
    EXPECT_EQ(*rebuilt, SwapchainStatus::ready);
    EXPECT_TRUE(same(swapchain->extent(), {64, 40}));

    // Mid-move the surface has no area: no swapchain, presentation pauses.
    rebuilt = swapchain->recreate({0, 0});
    ASSERT_OK(rebuilt);
    EXPECT_EQ(*rebuilt, SwapchainStatus::zero_extent);
    EXPECT_FALSE(swapchain->ready());
    EXPECT_EQ(swapchain->image_count(), 0U);
    EXPECT_TRUE(same(swapchain->requested_extent(), {0, 0}));

    // The extent comes back: so does the swapchain.
    rebuilt = swapchain->recreate({64, 40});
    ASSERT_OK(rebuilt);
    EXPECT_EQ(*rebuilt, SwapchainStatus::ready);
    EXPECT_TRUE(swapchain->ready());
    EXPECT_GT(swapchain->image_count(), 0U);

    // Surface lost: release the swapchain, replace the surface, rebuild on it.
    const VkSurfaceKHR old_surface = device->surface();
    swapchain->release();
    EXPECT_FALSE(swapchain->ready());
    auto surface = device->recreate_surface();
    ASSERT_OK(surface);
    EXPECT_EQ(*surface, device->surface());
    EXPECT_EQ(surfaces_made, 2);
    (void)old_surface; // destroyed by recreate_surface (validation checks no swapchain used it)
    swapchain->set_surface(*surface);
    rebuilt = swapchain->recreate({96, 60});
    ASSERT_OK(rebuilt);
    EXPECT_EQ(*rebuilt, SwapchainStatus::ready);
    EXPECT_TRUE(same(swapchain->extent(), {96, 60}));

    *swapchain = engine::rhi::Swapchain{}; // before the device destroys the surface

    engine::core::LogQuery query;
    query.since_seq = log_start;
    query.min_level = engine::core::LogLevel::warn;
    query.category = "vulkan";
    for (const auto& line : engine::core::log_ring().query(query).lines) {
        ADD_FAILURE() << line.message;
    }
}

} // namespace
