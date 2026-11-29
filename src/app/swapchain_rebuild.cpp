#include "app/swapchain_rebuild.hpp"

#include <format>

namespace quat::app {

SwapchainState ensure_swapchain(SurfaceHealth& health, SwapchainRebuildOps& ops,
                                VkExtent2D window_pixels) {
    using Step = SurfaceHealth::Step;
    // No swapchain at all (paused, or released before a failed surface
    // rebuild) is a rebuild too.
    if (!ops.swapchain_ready()) health.request_swapchain();
    const Step step = health.pending(ops.requested_extent(), window_pixels);
    if (step == Step::none) return SwapchainState::ready;

    if (!ops.idle_presentation()) return SwapchainState::failed;

    if (step == Step::rebuild_surface) {
        if (!health.surface_rebuilt()) {
            ops.log(std::format("[fatal] the window surface was lost {} times in a row without a "
                                "frame presented in between; giving up",
                                health.consecutive_surface_rebuilds()));
            return SwapchainState::failed;
        }
        ops.release_swapchain();
        auto surface = ops.recreate_surface();
        if (!surface) {
            ops.log("[fatal] surface recreate failed: " + surface.error());
            return SwapchainState::failed;
        }
        ops.set_surface(*surface);
        ops.log(std::format("[rhi] window surface recreated (attempt {})",
                            health.consecutive_surface_rebuilds()));
    }

    auto rebuilt = ops.rebuild(window_pixels);
    if (!rebuilt) {
        ops.log("[fatal] swapchain recreate failed: " + rebuilt.error());
        return SwapchainState::failed;
    }
    switch (*rebuilt) {
    case engine::rhi::SwapchainStatus::surface_lost:
        // Lost between the event and the rebuild (or right after a new
        // surface): the next frame makes a new one, within the bound.
        ops.log("[rhi] swapchain rebuild: surface lost; recreating it");
        health.request_surface();
        return SwapchainState::paused;
    case engine::rhi::SwapchainStatus::zero_extent:
        if (!health.paused()) {
            ops.log(std::format("[rhi] surface extent is 0x0 (window {}x{} px); presentation "
                                "paused until it has an area",
                                window_pixels.width, window_pixels.height));
        }
        health.swapchain_rebuilt(true);
        return SwapchainState::paused;
    case engine::rhi::SwapchainStatus::ready: break;
    }
    health.swapchain_rebuilt(false);
    if (auto done = ops.on_rebuilt(); !done) {
        ops.log("[fatal] " + done.error());
        return SwapchainState::failed;
    }
    return SwapchainState::ready;
}

} // namespace quat::app
