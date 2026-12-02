#pragma once

// OffscreenPresentTarget — the "virtual swapchain" of headless present mode
// (ROADMAP S11.3, issue #394): a ring of offscreen images standing in for a
// window's swapchain on a surface-less device, so the game renders frames,
// screenshots and profiles on a GPU without a window or a presentable surface
// (NVIDIA on Modal has no VK_EXT_headless_surface) and on CI without a
// display server.
//
// The images match what Swapchain builds for a window: an sRGB 8-bit colour
// format (B8G8R8A8_SRGB when the device can render to it, as surfaces
// prefer), the same usage (colour attachment, transfer source and
// destination) and, when the device supports it, mutable format with a UNORM
// view per image for the editor UI. One image per frame in flight.
//
// Acquire and present keep a window's synchronisation (see
// present_target.hpp): acquire signals the frame's image-ready semaphore with
// an empty vkQueueSubmit2 on the graphics queue, ordered after every earlier
// colour-attachment and transfer access on the queue (so the image's
// previous frame is done with it); present is an empty vkQueueSubmit2 that
// waits the render-finished semaphore and signals the present fence. Nothing
// is shown anywhere: screenshots and remote captures read the image back, and
// the frame leaves it in TRANSFER_SRC_OPTIMAL for them.
//
// Every call happens on the thread that submits frames (the graphics queue
// is externally synchronised).

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/present_target.hpp"

namespace engine::rhi {

class Device;

// The colour format an offscreen target renders: B8G8R8A8_SRGB when the
// device can render, blend, copy from and copy to it with optimal tiling (the
// format a window surface is preferred in, Swapchain::create), else
// R8G8B8A8_SRGB (always supported for those).
[[nodiscard]] VkFormat choose_offscreen_present_format(VkPhysicalDevice gpu);

class OffscreenPresentTarget final : public PresentTarget {
public:
    struct Options {
        // Ring size: the frame loop's frames in flight.
        std::uint32_t image_count = 2;
        // Also create a UNORM view per image (mutable format, as a window
        // swapchain with VK_KHR_swapchain_mutable_format); false behaves as a
        // driver without it (QUAT_NO_MUTABLE_SWAPCHAIN=1).
        bool mutable_format = true;
        // The colour format; VK_FORMAT_UNDEFINED chooses one
        // (choose_offscreen_present_format). Set it to render in a known
        // window's format (a comparison with that window's swapchain). It
        // must support colour attachment, blending and transfers.
        VkFormat format = VK_FORMAT_UNDEFINED;
    };

    // Builds the ring at `window_extent` (the window's or the requested
    // resolution, in pixels). A 0x0 extent is not an error: the target is
    // returned without images (ready() false, format() set), as Swapchain
    // does for a minimised window.
    [[nodiscard]] static std::expected<OffscreenPresentTarget, core::Error>
    create(const Device& device, GpuAllocator& allocator, VkExtent2D window_extent,
           Options options);

    OffscreenPresentTarget() = default;
    ~OffscreenPresentTarget() override = default;
    OffscreenPresentTarget(OffscreenPresentTarget&&) noexcept = default;
    OffscreenPresentTarget& operator=(OffscreenPresentTarget&&) noexcept = default;

    [[nodiscard]] PresentTargetKind kind() const override { return PresentTargetKind::offscreen; }
    [[nodiscard]] bool ready() const override { return !images_.empty(); }
    [[nodiscard]] VkFormat format() const override { return format_; }
    [[nodiscard]] VkExtent2D extent() const override { return extent_; }
    [[nodiscard]] VkExtent2D requested_extent() const override { return requested_extent_; }
    [[nodiscard]] std::span<const VkImage> images() const override { return image_handles_; }
    [[nodiscard]] std::span<const VkImageView> image_views() const override {
        return view_handles_;
    }
    [[nodiscard]] std::span<const VkImageView> unorm_image_views() const override {
        return unorm_view_handles_;
    }
    [[nodiscard]] VkImageLayout present_layout() const override {
        return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    }
    [[nodiscard]] bool present_fences_supported() const override { return true; }

    // Rebuilds the ring at `window_extent` (a resolution change). Same
    // precondition as PresentTarget::recreate: nothing in flight uses the old
    // images. The ring restarts at image 0.
    [[nodiscard]] std::expected<SwapchainStatus, core::Error>
    recreate(VkExtent2D window_extent) override;
    void release() noexcept override;

    // The next image of the ring; never blocks or times out. VK_ERROR_* only
    // when the signalling submit fails (device lost, out of memory).
    [[nodiscard]] VkResult acquire(std::uint64_t timeout_ns, VkSemaphore image_ready,
                                   std::uint32_t& index) override;
    [[nodiscard]] VkResult present(VkSemaphore render_done, std::uint32_t index,
                                   VkFence present_fence) override;

    // Whether the images were created mutable-format (unorm_image_views()
    // is then non-empty).
    [[nodiscard]] bool mutable_format() const { return !unorm_views_.empty(); }

private:
    [[nodiscard]] std::expected<SwapchainStatus, core::Error> build(VkExtent2D window_extent);

    const Device*          device_ = nullptr;    // non-owning
    GpuAllocator*          allocator_ = nullptr; // non-owning
    Options                options_{};
    VkFormat               format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D             extent_{};
    VkExtent2D             requested_extent_{};
    std::uint32_t          next_ = 0; // the image the next acquire returns
    std::vector<GpuImage>  images_;
    std::vector<ImageView> views_;
    std::vector<ImageView> unorm_views_;
    // Raw handles mirrored for the span accessors.
    std::vector<VkImage>     image_handles_;
    std::vector<VkImageView> view_handles_;
    std::vector<VkImageView> unorm_view_handles_;
};

} // namespace engine::rhi
