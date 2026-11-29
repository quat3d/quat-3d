// Device::recreate_surface — a new window surface after
// VK_ERROR_SURFACE_LOST_KHR (issue #234).

#include <cstdint>
#include <format>
#include <string>

#include "engine/rhi/device.hpp"
#include "engine/rhi/queue_submit.hpp"

namespace engine::rhi {

std::expected<VkSurfaceKHR, core::Error> Device::recreate_surface() {
    if (!create_surface_ || instance_ == VK_NULL_HANDLE) {
        return std::unexpected(
            core::Error{"recreate_surface: the device was created without a surface"});
    }
    // No swapchain refers to the old surface any more (the caller released
    // it), so it may go now.
    if (surface_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
    }
    auto surface = create_surface_(instance_);
    if (!surface) return std::unexpected(surface.error());
    if (*surface == VK_NULL_HANDLE) {
        return std::unexpected(core::Error{"recreate_surface: create_surface returned null"});
    }
    surface_ = *surface;

    // The device was chosen for the first surface; the queue family that
    // presents must also present to this one.
    VkBool32 supported = VK_FALSE;
    const VkResult r = vkGetPhysicalDeviceSurfaceSupportKHR(
        physical_device_, queue_families_.present, surface_, &supported);
    if (r == VK_ERROR_SURFACE_LOST_KHR) {
        // Lost again already (the window moved on mid-recreate): hand the
        // surface back anyway. The swapchain build on it reports
        // SwapchainStatus::surface_lost, which the frame loop counts against
        // its bound on consecutive surface rebuilds, instead of failing here.
        return surface_;
    }
    if (r != VK_SUCCESS) {
        return std::unexpected(core::Error{
            queue_error_message("recreate_surface", "vkGetPhysicalDeviceSurfaceSupportKHR", r)});
    }
    if (supported != VK_TRUE) {
        return std::unexpected(core::Error{std::format(
            "recreate_surface: queue family {} of {} cannot present to the new surface (the "
            "window is on a display this GPU does not drive)",
            queue_families_.present, properties_.deviceName)});
    }
    return surface_;
}

} // namespace engine::rhi
