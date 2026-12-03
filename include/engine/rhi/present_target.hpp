#pragma once

// PresentTarget — what the frame loop renders its final image into and hands
// over at the end of a frame (ROADMAP S11.3, issue #394). Two implementations:
//
//   Swapchain               a window surface's VkSwapchainKHR (swapchain.hpp)
//   OffscreenPresentTarget  a ring of offscreen images on a surface-less device
//                           (offscreen_present_target.hpp): QUAT_HEADLESS=1,
//                           for GPUs with no presentable surface (Modal's
//                           NVIDIA GPUs) and CI without a display server
//
// The frame loop (quat::app::FrameRenderer) only sees this interface, so it
// neither knows nor cares which one it draws into. Both keep the same
// synchronisation contract:
//
//   acquire(image_ready)   picks the image to draw and signals the binary
//                          semaphore `image_ready` once the image may be
//                          written; the frame's submit waits on it at
//                          k_acquire_wait_stage
//   present(render_done)   hands the image over once the binary semaphore
//                          `render_done` (signalled by the frame's submit) is
//                          signalled, consuming that signal, and signals
//                          `present_fence` (when given) once the hand-over is
//                          done, so a rebuild can wait presents out (#234)
//
// The frame leaves its image in present_layout(): PRESENT_SRC_KHR for a
// window, TRANSFER_SRC_OPTIMAL offscreen (read back by screenshots).
//
// The interface is the seam a second backend plugs into (CLAUDE.md
// "Platforms", ROADMAP P2/P5): it lives in the Vulkan RHI and speaks Vulkan
// handles, as the render graph it feeds does; nothing above the frame loop
// sees it.

#include <cstdint>
#include <expected>
#include <span>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"

namespace engine::rhi {

// What a present target (re)build produced.
enum class SwapchainStatus : std::uint8_t {
    ready,        // images exist at extent()
    zero_extent,  // the surface is 0x0 (minimised, or mid-move between displays):
                  // no images; rebuild again once the extent is non-zero
    surface_lost, // VK_ERROR_SURFACE_LOST_KHR: no swapchain; recreate the
                  // surface (Device::recreate_surface), set_surface, rebuild.
                  // Never reported by an offscreen target.
};

enum class PresentTargetKind : std::uint8_t {
    window,    // Swapchain: presents to a window surface
    offscreen, // OffscreenPresentTarget: no surface; present hands the image back
};

[[nodiscard]] const char* present_target_kind_name(PresentTargetKind kind);

class PresentTarget {
public:
    PresentTarget() = default;
    virtual ~PresentTarget() = default;
    PresentTarget(const PresentTarget&) = delete;
    PresentTarget& operator=(const PresentTarget&) = delete;

    [[nodiscard]] virtual PresentTargetKind kind() const = 0;

    // Whether images exist (false while paused on a 0x0 extent, or after
    // release()).
    [[nodiscard]] virtual bool ready() const = 0;
    [[nodiscard]] virtual VkFormat format() const = 0;
    [[nodiscard]] virtual VkExtent2D extent() const = 0;
    // The window pixel extent the target was last built for (the argument of
    // create / recreate); differs from extent() when a surface dictates its
    // own size. A different window pixel size means the target is stale.
    [[nodiscard]] virtual VkExtent2D requested_extent() const = 0;
    [[nodiscard]] std::uint32_t image_count() const {
        return static_cast<std::uint32_t>(images().size());
    }
    [[nodiscard]] virtual std::span<const VkImage> images() const = 0;
    [[nodiscard]] virtual std::span<const VkImageView> image_views() const = 0;
    // One UNORM-format view per image (same order as images()) of a
    // mutable-format sRGB target; empty otherwise. Hand it to
    // RenderGraph::set_unorm_view: the editor UI blends in gamma space
    // through it.
    [[nodiscard]] virtual std::span<const VkImageView> unorm_image_views() const = 0;

    // The layout a frame leaves its image in before present().
    [[nodiscard]] virtual VkImageLayout present_layout() const = 0;
    // Whether present() can signal a fence (VK_EXT_swapchain_maintenance1
    // for a window; always offscreen). Without it a rebuild idles the
    // present queue instead.
    [[nodiscard]] virtual bool present_fences_supported() const = 0;

    // Rebuilds the images for a window of `window_extent` pixels (a resize, a
    // display or scale change, an out-of-date acquire / present), keeping
    // format() whenever possible. The caller has waited for every frame AND
    // every present that used the old images (FrameFences::wait_all +
    // drain_presents). Does not idle the device itself.
    [[nodiscard]] virtual std::expected<SwapchainStatus, core::Error>
    recreate(VkExtent2D window_extent) = 0;
    // Destroys the images (same precondition as recreate()); a later
    // recreate() builds them again.
    virtual void release() noexcept = 0;

    // Picks the image to draw into (`index`) and signals `image_ready` once it
    // may be written. VK_SUCCESS / VK_SUBOPTIMAL_KHR: acquired. A window may
    // also return VK_ERROR_OUT_OF_DATE_KHR, VK_ERROR_SURFACE_LOST_KHR,
    // VK_TIMEOUT / VK_NOT_READY (after `timeout_ns`) or a fault
    // (FrameFences::after_acquire classifies them).
    [[nodiscard]] virtual VkResult acquire(std::uint64_t timeout_ns, VkSemaphore image_ready,
                                           std::uint32_t& index) = 0;
    // Hands image `index` over once `render_done` is signalled (consuming the
    // signal) and signals `present_fence` (VK_NULL_HANDLE: none; only when
    // present_fences_supported()) when done. The result is classified by
    // SurfaceHealth::after_present.
    [[nodiscard]] virtual VkResult present(VkSemaphore render_done, std::uint32_t index,
                                           VkFence present_fence) = 0;

protected:
    PresentTarget(PresentTarget&&) noexcept = default;
    PresentTarget& operator=(PresentTarget&&) noexcept = default;
};

} // namespace engine::rhi
