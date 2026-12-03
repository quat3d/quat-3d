#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/present_target.hpp"

namespace engine::rhi {

class Device;

// The swapchain image extent for a surface with capabilities `caps` and a
// window measured at `window_pixels` (SDL_GetWindowSizeInPixels: the
// framebuffer size, which on a high-density display is the window's point
// size times its pixel density). A surface that reports its current extent
// gets exactly that; one that leaves it to the swapchain (0xFFFFFFFF, as on
// Wayland) gets the window's pixel size clamped to the supported range.
[[nodiscard]] VkExtent2D choose_swapchain_extent(const VkSurfaceCapabilitiesKHR& caps,
                                                 VkExtent2D window_pixels);

// True when a swapchain built for window pixel extent `requested`
// (Swapchain::requested_extent) no longer matches the window's current pixel
// extent — a resize, or the same window moved between displays of different
// pixel density — and must be recreated.
[[nodiscard]] inline bool swapchain_is_stale(VkExtent2D requested, VkExtent2D window_pixels) {
    return requested.width != window_pixels.width || requested.height != window_pixels.height;
}

// True when a surface with capabilities `caps` and a window of `window_pixels`
// has no area to present to: the surface reports a 0x0 current extent, or
// leaves the size to the swapchain and the window has no pixels.
[[nodiscard]] bool surface_extent_is_zero(const VkSurfaceCapabilitiesKHR& caps,
                                          VkExtent2D window_pixels);

// Owns the VkSwapchainKHR and its image views. The surface is owned elsewhere
// (normally the Device, via CreateInfo::create_surface); the swapchain only
// references it, and creation fails clearly when the device's present queue
// family cannot present to it. FIFO present mode (always available),
// preferring a B8G8R8A8_SRGB surface format. Images are rendered on the
// graphics queue and presented with Device::present_queue(). With
// VK_KHR_swapchain_mutable_format (Device::swapchain_mutable_format) an sRGB
// swapchain is created mutable-format and each image also gets a view in its
// UNORM twin format (unorm_image_views), through which the editor UI blends
// in gamma space. The window implementation of PresentTarget.
class Swapchain final : public PresentTarget {
public:
    // Builds the first swapchain. A zero-extent surface is not an error: the
    // swapchain is returned without images (ready() false, format() set) and
    // the frame loop rebuilds it. A surface lost before the first build is:
    // the pipelines built against format() need a real one.
    [[nodiscard]] static std::expected<Swapchain, core::Error>
    create(const Device& device, VkSurfaceKHR surface, VkExtent2D window_extent);

    Swapchain() = default;
    ~Swapchain() override;

    Swapchain(Swapchain&& other) noexcept;
    Swapchain& operator=(Swapchain&& other) noexcept;
    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    // Rebuilds the swapchain against the surface's current capabilities (a
    // resize, a display or scale change, an out-of-date acquire / present),
    // keeping format() whenever the surface still offers it. The old
    // swapchain is handed over as oldSwapchain and destroyed after. The
    // caller has waited for every frame AND every present that used the old
    // images (FrameFences::wait_all + drain_presents): the frame fences
    // cover queue submits only, and destroying a swapchain with a present in
    // flight is undefined (VUID-vkDestroySwapchainKHR-swapchain-01282).
    // Does not idle the device itself (#110, #184).
    [[nodiscard]] std::expected<SwapchainStatus, core::Error>
    recreate(VkExtent2D window_extent) override;
    // Destroys the swapchain and its views, keeping the device and surface
    // references: a lost surface may only be destroyed once no swapchain
    // refers to it (VUID-vkDestroySurfaceKHR-surface-01266). Same
    // precondition as recreate().
    void release() noexcept override;
    // Points the next recreate() at `surface` (after Device::recreate_surface).
    // Call after release().
    void set_surface(VkSurfaceKHR surface) { surface_ = surface; }
    // Whether a swapchain exists (false while paused on a 0x0 surface, or
    // after release()).
    [[nodiscard]] bool ready() const override { return swapchain_ != VK_NULL_HANDLE; }

    [[nodiscard]] PresentTargetKind kind() const override { return PresentTargetKind::window; }
    [[nodiscard]] VkSwapchainKHR handle() const { return swapchain_; }
    [[nodiscard]] VkFormat format() const override { return format_; }
    [[nodiscard]] VkExtent2D extent() const override { return extent_; }
    // The window pixel extent the swapchain was last built for (the argument
    // of create / recreate); differs from extent() when the surface dictates
    // its own size. A different window pixel size means the swapchain is stale.
    [[nodiscard]] VkExtent2D requested_extent() const override { return requested_extent_; }
    [[nodiscard]] std::span<const VkImage> images() const override { return images_; }
    [[nodiscard]] std::span<const VkImageView> image_views() const override {
        return image_views_;
    }
    // One UNORM-format view per image (same order as images()) of a
    // mutable-format sRGB swapchain; empty otherwise (no extension, or the
    // surface format is not sRGB). Hand it to RenderGraph::set_unorm_view.
    [[nodiscard]] std::span<const VkImageView> unorm_image_views() const override {
        return unorm_image_views_;
    }

    [[nodiscard]] VkImageLayout present_layout() const override {
        return VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    }
    // With VK_EXT_swapchain_maintenance1 (VkSwapchainPresentFenceInfoEXT).
    [[nodiscard]] bool present_fences_supported() const override;
    // vkAcquireNextImageKHR.
    [[nodiscard]] VkResult acquire(std::uint64_t timeout_ns, VkSemaphore image_ready,
                                   std::uint32_t& index) override;
    // vkQueuePresentKHR on Device::present_queue().
    [[nodiscard]] VkResult present(VkSemaphore render_done, std::uint32_t index,
                                   VkFence present_fence) override;

private:
    [[nodiscard]] std::expected<SwapchainStatus, core::Error> build(VkExtent2D window_extent,
                                                                   VkSwapchainKHR old);
    void destroy_views() noexcept;
    void destroy_resources() noexcept;
    void destroy() noexcept;

    const Device*              device_  = nullptr;   // non-owning
    VkSurfaceKHR               surface_ = VK_NULL_HANDLE; // non-owning
    VkSwapchainKHR             swapchain_ = VK_NULL_HANDLE;
    VkFormat                   format_ = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR            color_space_ = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkExtent2D                 extent_{};
    VkExtent2D                 requested_extent_{};
    std::vector<VkImage>       images_;
    std::vector<VkImageView>   image_views_;
    std::vector<VkImageView>   unorm_image_views_;
};

} // namespace engine::rhi
