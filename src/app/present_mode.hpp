#pragma once

// The application's present mode (ROADMAP S11.3, issue #394): a window
// surface and its swapchain, or headless (QUAT_HEADLESS=1) — a surface-less
// device rendering into an offscreen ring (engine/rhi/offscreen_present_target
// .hpp). Headless keeps SDL for events, timing and the editor's input
// backend, on SDL's "offscreen" video driver: its window has a size and
// events but no display and no Vulkan surface. It is selected explicitly and
// never a silent fallback: a window that cannot get a surface still fails.

#include <cstdint>
#include <expected>
#include <memory>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"

struct SDL_Window;

namespace engine::rhi {
class Device;
class GpuAllocator;
class PresentTarget;
class Swapchain;
} // namespace engine::rhi

namespace quat::app {

enum class PresentMode : std::uint8_t { window, headless };

[[nodiscard]] const char* present_mode_name(PresentMode mode);

// SDL's video driver for `mode`, set as SDL_HINT_VIDEO_DRIVER before
// SDL_Init: "offscreen" when headless; null for a window (SDL chooses).
[[nodiscard]] const char* sdl_video_driver(PresentMode mode);

// The present target the frame loop draws into, and the window swapchain
// behind it (null when headless) for surface replacement (#234).
struct PresentTargets {
    std::unique_ptr<engine::rhi::PresentTarget> target;
    engine::rhi::Swapchain*                     window_swapchain = nullptr;
};

// Builds the target for `mode` at `window_pixels`: a Swapchain on the
// device's surface, or an OffscreenPresentTarget with `frames_in_flight`
// images. `mutable_format` false behaves as a driver without
// VK_KHR_swapchain_mutable_format (QUAT_NO_MUTABLE_SWAPCHAIN=1) in both modes.
// Logs one line naming the mode, size and format.
[[nodiscard]] std::expected<PresentTargets, engine::core::Error>
create_present_targets(PresentMode mode, const engine::rhi::Device& device,
                       engine::rhi::GpuAllocator& allocator, VkExtent2D window_pixels,
                       std::uint32_t frames_in_flight, bool mutable_format);

} // namespace quat::app
