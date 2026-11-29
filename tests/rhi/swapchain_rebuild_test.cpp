// Issue #234: the swapchain rebuild path a display move takes, on a
// VK_EXT_headless_surface (its extent is the swapchain's choice, so a 0x0
// window is a 0x0 surface). Real frames are acquired, submitted and
// presented before and after every rebuild, through FrameFences with present
// fences (VK_EXT_swapchain_maintenance1) as the frame loop uses them: a
// rebuild at a new size hands the old swapchain over once its presents are
// drained, a 0x0 surface yields no swapchain (paused) and the next non-zero
// rebuild brings it back, and a lost surface is replaced through
// Device::recreate_surface after Swapchain::release. The validation layer
// must report nothing along the way. (Lavapipe presents synchronously, so
// the ordering itself is asserted with a fake queue in
// tests/app/frame_sync_test.cpp, PresentFences.*.)

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "app/frame_sync.hpp"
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

// Presents frames on a swapchain the way FrameRenderer does: two slots, each
// with a command buffer and a frame fence (FrameFences, the real Vulkan ops),
// a present fence when the device has VK_EXT_swapchain_maintenance1, an
// acquire semaphore per slot and a render-finished semaphore per image.
class Presenter {
public:
    explicit Presenter(const engine::rhi::Device& device) : device_(device) {}
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;
    ~Presenter() {
        const VkDevice vk = device_.handle();
        vkDeviceWaitIdle(vk);
        fences_.destroy();
        for (VkSemaphore s : acquired_) vkDestroySemaphore(vk, s, nullptr);
        for (VkSemaphore s : rendered_) vkDestroySemaphore(vk, s, nullptr);
        if (pool_ != VK_NULL_HANDLE) vkDestroyCommandPool(vk, pool_, nullptr);
    }

    [[nodiscard]] bool create() {
        const VkDevice vk = device_.handle();
        VkCommandPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool.queueFamilyIndex = device_.queue_families().graphics;
        if (vkCreateCommandPool(vk, &pool, nullptr, &pool_) != VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc.commandPool = pool_;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 2;
        if (vkAllocateCommandBuffers(vk, &alloc, cmds_.data()) != VK_SUCCESS) return false;
        for (VkSemaphore& s : acquired_) s = semaphore();
        return fences_.create(quat::app::make_vulkan_queue_sync_ops(vk, device_.graphics_queue(),
                                                                    device_.present_queue()),
                              2, 10'000'000'000ULL)
                   .has_value() &&
               fences_.enable_present_fences(device_.swapchain_maintenance1()).has_value();
    }

    // Acquire -> transition to PRESENT_SRC -> submit -> present. The result
    // of the present.
    [[nodiscard]] VkResult present(const engine::rhi::Swapchain& swapchain) {
        const VkDevice vk = device_.handle();
        const std::uint32_t slot = frame_ % 2;
        if (!fences_.wait(slot) || !fences_.reset(slot)) return VK_ERROR_DEVICE_LOST;
        std::uint32_t image = 0;
        const VkResult acquired = vkAcquireNextImageKHR(vk, swapchain.handle(), 1'000'000'000ULL,
                                                        acquired_[slot], VK_NULL_HANDLE, &image);
        if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) return acquired;
        while (rendered_.size() < swapchain.image_count()) rendered_.push_back(semaphore());

        VkCommandBuffer cmd = cmds_[slot];
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);
        VkImageMemoryBarrier2 barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = swapchain.images()[image];
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(cmd, &dep);
        vkEndCommandBuffer(cmd);

        VkSemaphoreSubmitInfo wait{};
        wait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        wait.semaphore = acquired_[slot];
        wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSemaphoreSubmitInfo signal{};
        signal.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        signal.semaphore = rendered_[image];
        signal.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkCommandBufferSubmitInfo cmd_info{};
        cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        cmd_info.commandBuffer = cmd;
        VkSubmitInfo2 submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        submit.waitSemaphoreInfoCount = 1;
        submit.pWaitSemaphoreInfos = &wait;
        submit.commandBufferInfoCount = 1;
        submit.pCommandBufferInfos = &cmd_info;
        submit.signalSemaphoreInfoCount = 1;
        submit.pSignalSemaphoreInfos = &signal;
        if (!fences_.submit(slot, submit)) return VK_ERROR_DEVICE_LOST;

        const auto fence = fences_.present_fence(slot);
        if (!fence) return VK_ERROR_DEVICE_LOST;
        if (*fence != VK_NULL_HANDLE) ++fenced_presents_;
        VkSwapchainPresentFenceInfoEXT fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_FENCE_INFO_EXT;
        fence_info.swapchainCount = 1;
        fence_info.pFences = &*fence;
        const VkSwapchainKHR sc = swapchain.handle();
        VkPresentInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        info.pNext = *fence != VK_NULL_HANDLE ? &fence_info : nullptr;
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &rendered_[image];
        info.swapchainCount = 1;
        info.pSwapchains = &sc;
        info.pImageIndices = &image;
        const VkResult presented = vkQueuePresentKHR(device_.present_queue(), &info);
        fences_.presented(slot, presented);
        ++frame_;
        return presented;
    }

    // What FrameRenderer's rebuild waits for before destroying anything.
    [[nodiscard]] bool idle() { return fences_.wait_all() && fences_.drain_presents(); }
    [[nodiscard]] const quat::app::FrameFences& fences() const { return fences_; }
    [[nodiscard]] int fenced_presents() const { return fenced_presents_; }

private:
    [[nodiscard]] VkSemaphore semaphore() const {
        VkSemaphoreCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkSemaphore s = VK_NULL_HANDLE;
        vkCreateSemaphore(device_.handle(), &info, nullptr, &s);
        return s;
    }

    const engine::rhi::Device&     device_;
    VkCommandPool                  pool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, 2> cmds_{};
    std::array<VkSemaphore, 2>     acquired_{};
    std::vector<VkSemaphore>       rendered_;
    quat::app::FrameFences         fences_;
    std::uint32_t                  frame_ = 0;
    int                            fenced_presents_ = 0;
};

// Frames are presented before every rebuild and on every rebuilt swapchain:
// the old swapchain is retired into the new one (oldSwapchain) after its
// presents are drained, a 0x0 surface pauses with no swapchain, and a lost
// surface is replaced after the swapchain is released. The validation layer
// must report nothing.
TEST(GpuSwapchainRebuild, FramesPresentAcrossResizePauseAndSurfaceReplacement) {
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
    const VkFormat format = swapchain->format();
    {
        Presenter presenter(*device);
        ASSERT_TRUE(presenter.create());
        // Present fences whenever the device offers them (lavapipe and
        // MoltenVK do): a rebuild then waits on them, not on the queue.
        EXPECT_EQ(presenter.fences().present_fences_enabled(), device->swapchain_maintenance1());
        for (int i = 0; i < 3; ++i) ASSERT_EQ(presenter.present(*swapchain), VK_SUCCESS);

        // The window moved to a display of another density.
        ASSERT_TRUE(presenter.idle());
        auto rebuilt = swapchain->recreate({64, 40});
        ASSERT_OK(rebuilt);
        EXPECT_EQ(*rebuilt, SwapchainStatus::ready);
        EXPECT_TRUE(same(swapchain->extent(), {64, 40}));
        EXPECT_EQ(swapchain->format(), format) << "the format is kept across a rebuild";
        for (int i = 0; i < 3; ++i) ASSERT_EQ(presenter.present(*swapchain), VK_SUCCESS);

        // Mid-move the surface has no area: no swapchain, presentation pauses.
        ASSERT_TRUE(presenter.idle());
        rebuilt = swapchain->recreate({0, 0});
        ASSERT_OK(rebuilt);
        EXPECT_EQ(*rebuilt, SwapchainStatus::zero_extent);
        EXPECT_FALSE(swapchain->ready());
        EXPECT_EQ(swapchain->image_count(), 0U);
        EXPECT_EQ(swapchain->format(), format) << "never UNDEFINED while paused";

        // The extent comes back: so does the swapchain.
        rebuilt = swapchain->recreate({64, 40});
        ASSERT_OK(rebuilt);
        EXPECT_EQ(*rebuilt, SwapchainStatus::ready);
        for (int i = 0; i < 3; ++i) ASSERT_EQ(presenter.present(*swapchain), VK_SUCCESS);

        // Surface lost: drain, release the swapchain, replace the surface,
        // rebuild on it, present again.
        ASSERT_TRUE(presenter.idle());
        swapchain->release();
        EXPECT_FALSE(swapchain->ready());
        auto surface = device->recreate_surface();
        ASSERT_OK(surface);
        EXPECT_EQ(*surface, device->surface());
        EXPECT_EQ(surfaces_made, 2);
        swapchain->set_surface(*surface);
        rebuilt = swapchain->recreate({96, 60});
        ASSERT_OK(rebuilt);
        EXPECT_EQ(*rebuilt, SwapchainStatus::ready);
        EXPECT_TRUE(same(swapchain->extent(), {96, 60}));
        for (int i = 0; i < 3; ++i) ASSERT_EQ(presenter.present(*swapchain), VK_SUCCESS);
        ASSERT_TRUE(presenter.idle());
        if (device->swapchain_maintenance1()) {
            EXPECT_EQ(presenter.fenced_presents(), 12) << "every present carried its fence";
        }
        EXPECT_FALSE(presenter.fences().fault().has_value());
    }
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
