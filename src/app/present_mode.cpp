#include "app/present_mode.hpp"

#include <cstdio>
#include <utility>

#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/offscreen_present_target.hpp"
#include "engine/rhi/present_target.hpp"
#include "engine/rhi/swapchain.hpp"

namespace quat::app {

const char* present_mode_name(PresentMode mode) {
    switch (mode) {
    case PresentMode::window: return "window";
    case PresentMode::headless: return "headless";
    }
    return "unknown";
}

const char* sdl_video_driver(PresentMode mode) {
    return mode == PresentMode::headless ? "offscreen" : nullptr;
}

std::expected<PresentTargets, engine::core::Error>
create_present_targets(PresentMode mode, const engine::rhi::Device& device,
                       engine::rhi::GpuAllocator& allocator, VkExtent2D window_pixels,
                       std::uint32_t frames_in_flight, bool mutable_format) {
    PresentTargets out;
    if (mode == PresentMode::headless) {
        auto offscreen = engine::rhi::OffscreenPresentTarget::create(
            device, allocator, window_pixels,
            {.image_count = frames_in_flight, .mutable_format = mutable_format});
        if (!offscreen) return std::unexpected(offscreen.error());
        std::fprintf(stderr,
                     "[app] headless present mode: %u offscreen images of %ux%u px, format %d%s "
                     "(no window surface)\n",
                     offscreen->image_count(), offscreen->extent().width,
                     offscreen->extent().height, static_cast<int>(offscreen->format()),
                     offscreen->mutable_format() ? ", with UNORM views" : "");
        out.target = std::make_unique<engine::rhi::OffscreenPresentTarget>(std::move(*offscreen));
        return out;
    }
    auto swapchain = engine::rhi::Swapchain::create(device, device.surface(), window_pixels);
    if (!swapchain) return std::unexpected(swapchain.error());
    auto owned = std::make_unique<engine::rhi::Swapchain>(std::move(*swapchain));
    out.window_swapchain = owned.get();
    out.target = std::move(owned);
    (void)mutable_format; // the window's mutable format follows the device (Device::create)
    return out;
}

} // namespace quat::app
