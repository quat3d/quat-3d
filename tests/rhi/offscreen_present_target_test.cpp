// ROADMAP S11.3 / issue #394: the offscreen "virtual swapchain" of headless
// present mode (engine/rhi/offscreen_present_target.hpp), driven through the
// PresentTarget interface the frame loop uses, the way FrameRenderer drives
// it: two frame slots with a fence each (FrameFences, the real Vulkan ops),
// present fences, an acquire semaphore per slot and a render-finished
// semaphore per image. Each frame renders (dynamic rendering, a clear and a
// clear-attachments rectangle), round-trips its image through TRANSFER_SRC
// for a readback as the screenshot path does, and leaves it in the target's
// present layout. Covered:
//   * N frames on a surface-less device, the last one read back exactly;
//   * a resolution change through the frame loop's own rebuild sequence
//     (quat::app::ensure_swapchain), including a 0x0 pause;
//   * the same frames through a real Swapchain on a VK_EXT_headless_surface
//     (lavapipe) produce byte-identical images: headless captures match
//     windowed ones.
// The validation layer (--validation) must report nothing along the way.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "app/frame_sync.hpp"
#include "app/surface_health.hpp"
#include "app/swapchain_rebuild.hpp"
#include "engine/core/log.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/offscreen_present_target.hpp"
#include "engine/rhi/present_target.hpp"
#include "engine/rhi/swapchain.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

using engine::rhi::OffscreenPresentTarget;
using engine::rhi::PresentTarget;
using engine::rhi::SwapchainStatus;

constexpr std::uint32_t k_slots = 2;

[[nodiscard]] bool same(VkExtent2D a, VkExtent2D b) {
    return a.width == b.width && a.height == b.height;
}

// What a frame draws: the whole image cleared to `background`, and a
// rectangle in its top-left quarter cleared to `box`.
struct FrameContent {
    VkClearColorValue background{};
    VkClearColorValue box{};
};

[[nodiscard]] FrameContent content_for(std::uint32_t frame) {
    const float f = static_cast<float>(frame % 7) / 7.0F;
    FrameContent c;
    c.background.float32[0] = 0.1F + 0.5F * f;
    c.background.float32[1] = 0.25F;
    c.background.float32[2] = 0.9F - 0.5F * f;
    c.background.float32[3] = 1.0F;
    c.box.float32[0] = 0.8F;
    c.box.float32[1] = 0.05F + 0.6F * f;
    c.box.float32[2] = 0.3F;
    c.box.float32[3] = 1.0F;
    return c;
}

void image_barrier(VkCommandBuffer cmd, VkImage image, VkPipelineStageFlags2 src_stage,
                   VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                   VkAccessFlags2 dst_access, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = src_stage;
    barrier.srcAccessMask = src_access;
    barrier.dstStageMask = dst_stage;
    barrier.dstAccessMask = dst_access;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
}

// The frame loop over any PresentTarget (see the file comment).
class Presenter {
public:
    Presenter(const engine::rhi::Device& device, engine::rhi::GpuAllocator& allocator)
        : device_(device), allocator_(allocator) {}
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

    [[nodiscard]] bool create(bool present_fences) {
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
        alloc.commandBufferCount = k_slots;
        if (vkAllocateCommandBuffers(vk, &alloc, cmds_.data()) != VK_SUCCESS) return false;
        for (VkSemaphore& s : acquired_) s = semaphore();
        return fences_.create(quat::app::make_vulkan_queue_sync_ops(vk, device_.graphics_queue(),
                                                                    device_.present_queue()),
                              k_slots, 10'000'000'000ULL)
                   .has_value() &&
               fences_.enable_present_fences(present_fences).has_value();
    }

    // One frame: wait the slot, acquire, render `content`, read the image
    // back, submit, present. The present's result (or the acquire's when it
    // failed).
    [[nodiscard]] VkResult frame(PresentTarget& target, const FrameContent& content) {
        const std::uint32_t slot = frame_ % k_slots;
        if (!fences_.wait(slot)) return VK_ERROR_DEVICE_LOST;
        std::uint32_t image = 0;
        const VkResult acquired = target.acquire(1'000'000'000ULL, acquired_[slot], image);
        if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) return acquired;
        if (!fences_.reset(slot)) return VK_ERROR_DEVICE_LOST;
        while (rendered_.size() < target.image_count()) rendered_.push_back(semaphore());
        if (!ensure_readback(slot, target.extent())) return VK_ERROR_OUT_OF_DEVICE_MEMORY;

        VkCommandBuffer cmd = cmds_[slot];
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);
        record(cmd, target, image, content, readback_[slot].handle());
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
        const VkResult presented = target.present(rendered_[image], image, *fence);
        fences_.presented(slot, presented);
        last_slot_ = slot;
        last_extent_ = target.extent();
        ++frame_;
        return presented;
    }

    // The last frame's pixels (4 bytes each, in the target's format), once
    // its slot's fence signalled.
    [[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> last_pixels() {
        if (!fences_.wait(last_slot_)) return std::unexpected("frame fence wait failed");
        const engine::rhi::GpuBuffer& buffer = readback_[last_slot_];
        if (!buffer.invalidate_mapped()) return std::unexpected("invalidate failed");
        const std::size_t bytes =
            static_cast<std::size_t>(last_extent_.width) * last_extent_.height * 4;
        const auto* data = static_cast<const std::uint8_t*>(buffer.mapped());
        return std::vector<std::uint8_t>(data, data + bytes);
    }

    // What the frame loop's rebuild waits for before destroying anything.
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

    [[nodiscard]] bool ensure_readback(std::uint32_t slot, VkExtent2D extent) {
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(extent.width) * extent.height * 4;
        if (readback_[slot].handle() != VK_NULL_HANDLE && readback_[slot].size() >= bytes) {
            return true;
        }
        auto buffer = allocator_.create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                               VMA_MEMORY_USAGE_AUTO,
                                               VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                                   VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!buffer) return false;
        readback_[slot] = std::move(*buffer);
        return true;
    }

    static void record(VkCommandBuffer cmd, const PresentTarget& target, std::uint32_t image,
                       const FrameContent& content, VkBuffer readback) {
        const VkImage handle = target.images()[image];
        const VkExtent2D extent = target.extent();
        // First touch: ordered after the acquire semaphore's stage.
        image_barrier(cmd, handle, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo color{};
        color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        color.imageView = target.image_views()[image];
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.clearValue.color = content.background;
        VkRenderingInfo rendering{};
        rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering.renderArea = {{0, 0}, extent};
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color;
        vkCmdBeginRendering(cmd, &rendering);
        VkClearAttachment box{};
        box.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        box.colorAttachment = 0;
        box.clearValue.color = content.box;
        VkClearRect rect{};
        rect.rect = {{0, 0}, {extent.width / 2, extent.height / 2}};
        rect.layerCount = 1;
        vkCmdClearAttachments(cmd, 1, &box, 1, &rect);
        vkCmdEndRendering(cmd);

        // The screenshot round trip (frame_screenshot.cpp): TRANSFER_SRC,
        // copy, then the target's present layout, chained onto the stage the
        // render-finished semaphore is signalled at.
        image_barrier(cmd, handle, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {extent.width, extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1,
                               &region);
        image_barrier(cmd, handle, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target.present_layout());
    }

    const engine::rhi::Device&                device_;
    engine::rhi::GpuAllocator&                allocator_;
    VkCommandPool                             pool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, k_slots>      cmds_{};
    std::array<VkSemaphore, k_slots>          acquired_{};
    std::array<engine::rhi::GpuBuffer, k_slots> readback_{};
    std::vector<VkSemaphore>                  rendered_;
    quat::app::FrameFences                    fences_;
    std::uint32_t                             frame_ = 0;
    std::uint32_t                             last_slot_ = 0;
    VkExtent2D                                last_extent_{};
    int                                       fenced_presents_ = 0;
};

// The sRGB encoding of a linear value in [0, 1] as an 8-bit UNORM byte, as a
// hardware sRGB store rounds it (within one step).
[[nodiscard]] int srgb_byte(float linear) {
    const float s = linear <= 0.0031308F ? linear * 12.92F
                                         : 1.055F * std::pow(linear, 1.0F / 2.4F) - 0.055F;
    return static_cast<int>(s * 255.0F + 0.5F);
}

// The pixel at (x, y) as RGB, whatever the channel order of `format`.
[[nodiscard]] std::array<int, 3> rgb_at(std::span<const std::uint8_t> pixels, VkExtent2D extent,
                                        VkFormat format, std::uint32_t x, std::uint32_t y) {
    const std::uint8_t* p = pixels.data() + (static_cast<std::size_t>(y) * extent.width + x) * 4;
    const bool bgra = format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_B8G8R8A8_UNORM;
    return bgra ? std::array<int, 3>{p[2], p[1], p[0]} : std::array<int, 3>{p[0], p[1], p[2]};
}

void expect_color(std::span<const std::uint8_t> pixels, VkExtent2D extent, VkFormat format,
                  std::uint32_t x, std::uint32_t y, const VkClearColorValue& linear,
                  std::string_view what) {
    const std::array<int, 3> got = rgb_at(pixels, extent, format, x, y);
    for (int c = 0; c < 3; ++c) {
        EXPECT_NEAR(got[static_cast<std::size_t>(c)], srgb_byte(linear.float32[c]), 1)
            << what << " channel " << c << " at (" << x << ", " << y << ")";
    }
}

void expect_no_vulkan_warnings(std::uint64_t since) {
    engine::core::LogQuery query;
    query.since_seq = since;
    query.min_level = engine::core::LogLevel::warn;
    query.category = "vulkan";
    for (const auto& line : engine::core::log_ring().query(query).lines) {
        ADD_FAILURE() << line.message;
    }
}

// N frames on a surface-less device (the shared test device): every acquire
// and present succeeds, every present carries its fence, the ring cycles
// through its images, and the last frame reads back exactly what it drew.
TEST(GpuOffscreenPresent, RendersFramesAndReadsBackTheLast) {
    QUAT_REQUIRE_GPU(g);
    const std::uint64_t log_start = engine::core::log_ring().last_seq();
    auto target = OffscreenPresentTarget::create(g->device, g->allocator, {96, 64},
                                                 {.image_count = k_slots});
    ASSERT_OK(target);
    ASSERT_TRUE(target->ready());
    EXPECT_EQ(target->kind(), engine::rhi::PresentTargetKind::offscreen);
    EXPECT_EQ(target->image_count(), k_slots);
    EXPECT_TRUE(same(target->extent(), {96, 64}));
    EXPECT_TRUE(same(target->requested_extent(), {96, 64}));
    EXPECT_EQ(target->format(), engine::rhi::choose_offscreen_present_format(
                                    g->device.physical_device()));
    EXPECT_EQ(target->present_layout(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    EXPECT_TRUE(target->present_fences_supported());
    if (target->mutable_format()) {
        EXPECT_EQ(target->unorm_image_views().size(), k_slots);
    } else {
        EXPECT_TRUE(target->unorm_image_views().empty());
    }
    // QUAT_NO_MUTABLE_SWAPCHAIN=1's counterpart: no UNORM views.
    auto plain = OffscreenPresentTarget::create(g->device, g->allocator, {32, 32},
                                                {.image_count = k_slots, .mutable_format = false});
    ASSERT_OK(plain);
    EXPECT_FALSE(plain->mutable_format());
    EXPECT_TRUE(plain->unorm_image_views().empty());
    // A format nothing can render to is refused, not silently replaced.
    EXPECT_ERR(OffscreenPresentTarget::create(g->device, g->allocator, {32, 32},
                                              {.format = VK_FORMAT_D32_SFLOAT}));
    // A 0x0 request: no images yet, but a format (as a minimised window).
    auto empty = OffscreenPresentTarget::create(g->device, g->allocator, {0, 0}, {});
    ASSERT_OK(empty);
    EXPECT_FALSE(empty->ready());
    EXPECT_NE(empty->format(), VK_FORMAT_UNDEFINED);

    constexpr std::uint32_t k_frames = 7;
    {
        Presenter presenter(g->device, g->allocator);
        ASSERT_TRUE(presenter.create(target->present_fences_supported()));
        for (std::uint32_t i = 0; i < k_frames; ++i) {
            ASSERT_EQ(presenter.frame(*target, content_for(i)), VK_SUCCESS) << "frame " << i;
        }
        auto pixels = presenter.last_pixels();
        ASSERT_TRUE(pixels.has_value()) << pixels.error();
        const FrameContent last = content_for(k_frames - 1);
        expect_color(*pixels, target->extent(), target->format(), 70, 50, last.background,
                     "background");
        expect_color(*pixels, target->extent(), target->format(), 10, 10, last.box, "box");
        ASSERT_TRUE(presenter.idle());
        EXPECT_EQ(presenter.fenced_presents(), static_cast<int>(k_frames));
        EXPECT_FALSE(presenter.fences().fault().has_value());
    }
    expect_no_vulkan_warnings(log_start);
}

// The frame loop's rebuild sequence (app/swapchain_rebuild.hpp) over an
// offscreen target, as FrameRenderer::ensure_swapchain runs it.
class OffscreenRebuildOps final : public quat::app::SwapchainRebuildOps {
public:
    OffscreenRebuildOps(PresentTarget& target, Presenter& presenter)
        : target_(target), presenter_(presenter) {}
    bool swapchain_ready() const override { return target_.ready(); }
    VkExtent2D requested_extent() const override { return target_.requested_extent(); }
    bool idle_presentation() override {
        ++idles;
        return presenter_.idle();
    }
    void release_swapchain() override { target_.release(); }
    std::expected<VkSurfaceKHR, std::string> recreate_surface() override {
        ++surface_requests;
        return std::unexpected("an offscreen target has no surface");
    }
    void set_surface(VkSurfaceKHR /*surface*/) override {}
    std::expected<SwapchainStatus, std::string> rebuild(VkExtent2D window_pixels) override {
        ++rebuilds;
        auto rebuilt = target_.recreate(window_pixels);
        if (!rebuilt) return std::unexpected(rebuilt.error().message);
        return *rebuilt;
    }
    std::expected<void, std::string> on_rebuilt() override { return {}; }
    void log(std::string_view /*line*/) override {}

    int idles = 0;
    int rebuilds = 0;
    int surface_requests = 0;

private:
    PresentTarget& target_;
    Presenter&     presenter_;
};

// A resolution change (a remote or scripted window resize; headless has no
// user to drag the window) rebuilds the ring at the new size after the frames
// and presents in flight are waited out; a 0x0 size pauses; the size coming
// back resumes. The format and image count are kept, and no surface is ever
// asked for.
TEST(GpuOffscreenPresent, ResolutionChangeRebuildsTheRing) {
    QUAT_REQUIRE_GPU(g);
    const std::uint64_t log_start = engine::core::log_ring().last_seq();
    auto target = OffscreenPresentTarget::create(g->device, g->allocator, {64, 40},
                                                 {.image_count = k_slots});
    ASSERT_OK(target);
    const VkFormat format = target->format();
    {
        Presenter presenter(g->device, g->allocator);
        ASSERT_TRUE(presenter.create(true));
        OffscreenRebuildOps ops(*target, presenter);
        quat::app::SurfaceHealth health;
        using quat::app::SwapchainState;

        for (std::uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(quat::app::ensure_swapchain(health, ops, {64, 40}), SwapchainState::ready);
            ASSERT_EQ(presenter.frame(*target, content_for(i)), VK_SUCCESS);
        }
        EXPECT_EQ(ops.rebuilds, 0) << "an unchanged size rebuilds nothing";

        // The resolution changes: stale against the requested extent.
        ASSERT_EQ(quat::app::ensure_swapchain(health, ops, {128, 72}), SwapchainState::ready);
        EXPECT_EQ(ops.rebuilds, 1);
        EXPECT_EQ(ops.idles, 1) << "frames and presents drained before the rebuild";
        EXPECT_TRUE(same(target->extent(), {128, 72}));
        EXPECT_EQ(target->format(), format);
        EXPECT_EQ(target->image_count(), k_slots);
        for (std::uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(presenter.frame(*target, content_for(i)), VK_SUCCESS);
        }
        auto pixels = presenter.last_pixels();
        ASSERT_TRUE(pixels.has_value()) << pixels.error();
        expect_color(*pixels, {128, 72}, format, 120, 70, content_for(2).background,
                     "background after the resize");
        expect_color(*pixels, {128, 72}, format, 60, 30, content_for(2).box,
                     "box after the resize");

        // 0x0: paused with no images, format kept.
        EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {0, 0}), SwapchainState::paused);
        EXPECT_FALSE(target->ready());
        EXPECT_EQ(target->format(), format);
        // Back to a real size: rebuilt and drawing again.
        ASSERT_EQ(quat::app::ensure_swapchain(health, ops, {80, 48}), SwapchainState::ready);
        EXPECT_TRUE(same(target->extent(), {80, 48}));
        for (std::uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(presenter.frame(*target, content_for(i)), VK_SUCCESS);
        }
        // An explicit request (an out-of-date present on a window) rebuilds
        // at the same size.
        const int before = ops.rebuilds;
        health.request_swapchain();
        ASSERT_EQ(quat::app::ensure_swapchain(health, ops, {80, 48}), SwapchainState::ready);
        EXPECT_EQ(ops.rebuilds, before + 1);
        ASSERT_EQ(presenter.frame(*target, content_for(0)), VK_SUCCESS);
        ASSERT_TRUE(presenter.idle());
        EXPECT_EQ(ops.surface_requests, 0);
        EXPECT_FALSE(presenter.fences().fault().has_value());
    }
    expect_no_vulkan_warnings(log_start);
}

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

// The windowed path and the headless path render the same frames into
// byte-identical images: a real Swapchain (on lavapipe's
// VK_EXT_headless_surface, standing in for a window) and an
// OffscreenPresentTarget on the same device in the window's format, same
// frames, same readback. They also agree on whether the UI gets UNORM views.
// (Lavapipe's headless surface offers only R8G8B8A8_UNORM, unlike its X11
// surfaces' B8G8R8A8_SRGB, so the format is the window's, not the default
// choice; CI's headless check compares the default against a real Xvfb
// window.)
TEST(GpuOffscreenPresent, MatchesTheWindowSwapchainByteForByte) {
    QUAT_REQUIRE_GPU(g);
    if (!headless_surface_available()) {
        GTEST_SKIP() << "VK_EXT_headless_surface is not available (no window to compare with)";
    }
    const std::array<const char*, 2> instance_exts{VK_KHR_SURFACE_EXTENSION_NAME,
                                                   VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME};
    const std::uint64_t log_start = engine::core::log_ring().last_seq();
    auto device = engine::rhi::Device::create({
        .instance_extensions = instance_exts,
        .enable_validation = quat::test::gpu_options().validation,
        .application_name = "engine_tests_headless_present",
        .create_surface = make_headless,
        .on_debug_message = quat::test::report_validation_message,
    });
    ASSERT_OK(device);
    auto allocator = engine::rhi::GpuAllocator::create(*device);
    ASSERT_OK(allocator);
    constexpr VkExtent2D k_extent{120, 68};
    auto window = engine::rhi::Swapchain::create(*device, device->surface(), k_extent);
    ASSERT_OK(window);
    ASSERT_TRUE(window->ready());
    if (!same(window->extent(), k_extent)) {
        GTEST_SKIP() << "this driver's headless surface dictates its own extent";
    }
    auto offscreen = OffscreenPresentTarget::create(
        *device, *allocator, k_extent, {.image_count = k_slots, .format = window->format()});
    ASSERT_OK(offscreen);
    EXPECT_EQ(offscreen->format(), window->format());
    EXPECT_EQ(offscreen->unorm_image_views().empty(), window->unorm_image_views().empty())
        << "the editor UI must take the same blend path in both modes";

    constexpr std::uint32_t k_frames = 5;
    std::vector<std::uint8_t> windowed;
    std::vector<std::uint8_t> headless;
    {
        Presenter presenter(*device, *allocator);
        ASSERT_TRUE(presenter.create(window->present_fences_supported()));
        for (std::uint32_t i = 0; i < k_frames; ++i) {
            ASSERT_EQ(presenter.frame(*window, content_for(i)), VK_SUCCESS) << "frame " << i;
        }
        auto pixels = presenter.last_pixels();
        ASSERT_TRUE(pixels.has_value()) << pixels.error();
        windowed = std::move(*pixels);
        ASSERT_TRUE(presenter.idle());
    }
    {
        Presenter presenter(*device, *allocator);
        ASSERT_TRUE(presenter.create(offscreen->present_fences_supported()));
        for (std::uint32_t i = 0; i < k_frames; ++i) {
            ASSERT_EQ(presenter.frame(*offscreen, content_for(i)), VK_SUCCESS) << "frame " << i;
        }
        auto pixels = presenter.last_pixels();
        ASSERT_TRUE(pixels.has_value()) << pixels.error();
        headless = std::move(*pixels);
        ASSERT_TRUE(presenter.idle());
    }
    ASSERT_EQ(windowed.size(), headless.size());
    EXPECT_TRUE(windowed == headless) << "headless and windowed frames differ";
    *offscreen = OffscreenPresentTarget{}; // before the allocator
    *window = engine::rhi::Swapchain{};    // before the device destroys the surface
    expect_no_vulkan_warnings(log_start);
}

} // namespace
