#include "app/surface_health.hpp"

#include <cmath>
#include <format>

namespace quat::app {

PresentVerdict classify_present_result(VkResult result) {
    switch (result) {
    case VK_SUCCESS: return PresentVerdict::ok;
    case VK_SUBOPTIMAL_KHR:
    case VK_ERROR_OUT_OF_DATE_KHR: return PresentVerdict::rebuild_swapchain;
    case VK_ERROR_SURFACE_LOST_KHR: return PresentVerdict::rebuild_surface;
    default: return PresentVerdict::fault;
    }
}

namespace {

[[nodiscard]] bool same_scale(float a, float b) {
    return std::fabs(a - b) < 1e-3F;
}

[[nodiscard]] const char* event_name(SurfaceEventKind kind) {
    switch (kind) {
    case SurfaceEventKind::pixel_size_changed: return "pixel size changed";
    case SurfaceEventKind::display_changed: return "display changed";
    case SurfaceEventKind::display_scale_changed: return "display scale changed";
    }
    return "window event";
}

} // namespace

DisplayWatch::Outcome DisplayWatch::on_event(SurfaceEventKind kind, const WindowDisplay& now) {
    Outcome out;
    out.rebuild_swapchain = true;
    const bool moved = !last_ || last_->display_id != now.display_id;
    const bool rescaled = !last_ || !same_scale(last_->pixel_density, now.pixel_density) ||
                          !same_scale(last_->display_scale, now.display_scale);
    if (kind != SurfaceEventKind::pixel_size_changed && (moved || rescaled)) {
        out.log_line = std::format(
            "[rhi] window {}: display {} \"{}\", pixel density {:.2f}, display scale {:.2f}, "
            "{}x{} px; rebuilding the swapchain",
            event_name(kind), now.display_id, now.display_name, now.pixel_density,
            now.display_scale, now.pixels.width, now.pixels.height);
    }
    last_ = now;
    return out;
}

SurfaceHealth::Step SurfaceHealth::pending(VkExtent2D requested, VkExtent2D window) const {
    if (surface_wanted_) return Step::rebuild_surface;
    const bool stale = requested.width != window.width || requested.height != window.height;
    if (swapchain_wanted_ || paused_ || stale) return Step::rebuild_swapchain;
    return Step::none;
}

void SurfaceHealth::swapchain_rebuilt(bool zero_extent) {
    swapchain_wanted_ = false;
    paused_ = zero_extent;
}

PresentVerdict SurfaceHealth::after_present(VkResult result) {
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) presented();
    const PresentVerdict verdict = classify_present_result(result);
    if (verdict == PresentVerdict::rebuild_swapchain) request_swapchain();
    if (verdict == PresentVerdict::rebuild_surface) request_surface();
    return verdict;
}

bool SurfaceHealth::surface_rebuilt() {
    surface_wanted_ = false;
    swapchain_wanted_ = true; // a new surface always needs a new swapchain
    ++surface_rebuilds_;
    return surface_rebuilds_ <= k_max_surface_rebuilds;
}

} // namespace quat::app
