// FrameRenderer::ensure_swapchain — the surface / swapchain rebuild between
// frames (issue #234): after a resize, a move to another display or a change
// of its backing scale, an out-of-date acquire / present, or a lost surface.

#include <cstdio>

#include "app/frame_renderer.hpp"
#include "engine/rhi/swapchain.hpp"

namespace quat::app {

FrameRenderer::SwapchainState FrameRenderer::ensure_swapchain(VkExtent2D pixel_extent) {
    using Step = SurfaceHealth::Step;
    // No swapchain at all (it was created against a 0x0 or lost surface) is
    // a rebuild too.
    if (!swapchain_->ready()) surface_health_.request_swapchain();
    const Step step = surface_health_.pending(swapchain_->requested_extent(), pixel_extent);
    if (step == Step::none) return SwapchainState::ready;

    // Every frame that used the old images (and, for a lost surface, the old
    // surface) must be done before they are destroyed. The fence waits are
    // bounded: a GPU that hangs while the window moves is reported as a hang
    // (run() takes the device-loss path), never a frozen loop (#110, #184).
    if (auto idle = fences_.wait_all(); !idle) {
        std::fprintf(stderr, "[fatal] %s\n", describe_gpu_fault(idle.error()).c_str());
        return SwapchainState::failed;
    }

    if (step == Step::rebuild_surface) {
        if (!recreate_surface_) {
            std::fprintf(stderr, "[fatal] the window surface was lost and cannot be recreated\n");
            return SwapchainState::failed;
        }
        if (!surface_health_.surface_rebuilt()) {
            std::fprintf(stderr,
                         "[fatal] the window surface was lost %u times in a row without a frame "
                         "presented in between; giving up\n",
                         surface_health_.consecutive_surface_rebuilds());
            return SwapchainState::failed;
        }
        swapchain_->release(); // no swapchain may refer to the surface it destroys
        auto surface = recreate_surface_();
        if (!surface) {
            std::fprintf(stderr, "[fatal] surface recreate failed: %s\n",
                         surface.error().message.c_str());
            return SwapchainState::failed;
        }
        swapchain_->set_surface(*surface);
        std::fprintf(stderr, "[rhi] window surface recreated (attempt %u)\n",
                     surface_health_.consecutive_surface_rebuilds());
    }

    auto rebuilt = swapchain_->recreate(pixel_extent);
    if (!rebuilt) {
        std::fprintf(stderr, "[fatal] swapchain recreate failed: %s\n",
                     rebuilt.error().message.c_str());
        return SwapchainState::failed;
    }
    switch (*rebuilt) {
    case engine::rhi::SwapchainStatus::surface_lost:
        // Lost between the event and the rebuild: the next frame makes a new
        // surface (bounded by SurfaceHealth::k_max_surface_rebuilds).
        std::fprintf(stderr, "[rhi] swapchain rebuild: surface lost; recreating it\n");
        surface_health_.request_surface();
        return SwapchainState::paused;
    case engine::rhi::SwapchainStatus::zero_extent:
        if (!surface_health_.paused()) {
            std::fprintf(stderr, "[rhi] surface extent is 0x0 (window %ux%u px); presentation "
                                 "paused until it has an area\n",
                         pixel_extent.width, pixel_extent.height);
        }
        surface_health_.swapchain_rebuilt(true);
        return SwapchainState::paused;
    case engine::rhi::SwapchainStatus::ready: break;
    }
    surface_health_.swapchain_rebuilt(false);
    recreate_render_finished();
    std::fprintf(stderr, "[app] swapchain recreated: %ux%u px (window %ux%u px)\n",
                 swapchain_->extent().width, swapchain_->extent().height, pixel_extent.width,
                 pixel_extent.height);
    return SwapchainState::ready;
}

} // namespace quat::app
