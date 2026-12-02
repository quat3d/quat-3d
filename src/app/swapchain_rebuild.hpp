#pragma once

// The surface / swapchain rebuild the frame loop runs between frames (issue
// #234), as a sequence over a small ops interface so every branch is tested
// without a window (FrameRenderer::ensure_swapchain supplies the real ops).
//
//   1. idle_presentation: every frame AND every present on the old swapchain
//      is done (bounded fence waits; a present fence or the present queue).
//   2. lost surface only: release_swapchain (no swapchain may outlive its
//      surface), recreate_surface, set_surface. Counted against
//      SurfaceHealth::k_max_surface_rebuilds.
//   3. rebuild at the window's pixel size:
//        ready         -> on_rebuilt (semaphores, format-dependent passes)
//        zero_extent   -> paused (logged once) until the surface has an area
//        surface_lost  -> paused; the next frame recreates the surface
//      Errors (a failed wait, surface or rebuild) are fatal: logged, failed.

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include <vulkan/vulkan.h>

#include "app/surface_health.hpp"
#include "engine/rhi/present_target.hpp"

namespace quat::app {

// ensure_swapchain's outcome: draw, skip the frame (no swapchain yet), or stop.
enum class SwapchainState : std::uint8_t { ready, paused, failed };

class SwapchainRebuildOps {
public:
    SwapchainRebuildOps() = default;
    SwapchainRebuildOps(const SwapchainRebuildOps&) = delete;
    SwapchainRebuildOps& operator=(const SwapchainRebuildOps&) = delete;
    virtual ~SwapchainRebuildOps() = default;

    [[nodiscard]] virtual bool swapchain_ready() const = 0;
    [[nodiscard]] virtual VkExtent2D requested_extent() const = 0;
    // Step 1. False on a GPU fault (already reported: device-loss path).
    [[nodiscard]] virtual bool idle_presentation() = 0;
    virtual void release_swapchain() = 0;
    [[nodiscard]] virtual std::expected<VkSurfaceKHR, std::string> recreate_surface() = 0;
    virtual void set_surface(VkSurfaceKHR surface) = 0;
    [[nodiscard]] virtual std::expected<engine::rhi::SwapchainStatus, std::string>
    rebuild(VkExtent2D window_pixels) = 0;
    // After a ready rebuild. False (with a reason) is fatal.
    [[nodiscard]] virtual std::expected<void, std::string> on_rebuilt() = 0;
    virtual void log(std::string_view line) = 0;
};

// Runs the rebuild due for a window of `window_pixels`, if any.
[[nodiscard]] SwapchainState ensure_swapchain(SurfaceHealth& health, SwapchainRebuildOps& ops,
                                              VkExtent2D window_pixels);

} // namespace quat::app
