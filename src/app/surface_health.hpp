#pragma once

// SurfaceHealth / DisplayWatch — when the frame loop rebuilds the window
// surface and its swapchain (issue #234), kept window-free (game_world) so the
// decisions are tested without SDL or a display.
//
// A swapchain is rebuilt after a resize, a move to another display or a
// change of the display's backing scale (Retina <-> standard, a DisplayLink
// screen driven by a software framebuffer), and after an out-of-date or
// suboptimal acquire / present. VK_ERROR_SURFACE_LOST_KHR means the
// VkSurfaceKHR itself is gone (MoltenVK reports it when the window's
// CAMetalLayer moves to a display another device drives): the surface is
// recreated from the window first, then the swapchain. A surface whose
// current extent is 0x0 (mid-move, minimised) has no swapchain at all:
// presentation pauses until the extent is non-zero again.
//
// Device loss is not handled here: it stays on the fault path (frame_sync.hpp,
// device_loss.hpp).

#include <cstdint>
#include <optional>
#include <string>

#include <vulkan/vulkan.h>

namespace quat::app {

// What the frame loop does after vkQueuePresentKHR.
enum class PresentVerdict : std::uint8_t {
    ok,                // presented
    rebuild_swapchain, // VK_SUBOPTIMAL_KHR / VK_ERROR_OUT_OF_DATE_KHR
    rebuild_surface,   // VK_ERROR_SURFACE_LOST_KHR: new VkSurfaceKHR, then swapchain
    fault,             // anything else (device lost, out of memory): stop rendering
};

[[nodiscard]] PresentVerdict classify_present_result(VkResult result);

// The window events that concern the surface (Application translates SDL's).
enum class SurfaceEventKind : std::uint8_t {
    pixel_size_changed,    // SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED
    display_changed,       // SDL_EVENT_WINDOW_DISPLAY_CHANGED
    display_scale_changed, // SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED
};

// Where the window is, measured right after the event.
struct WindowDisplay {
    std::uint32_t display_id = 0;
    std::string   display_name;
    float         pixel_density = 1.0F; // SDL_GetWindowPixelDensity
    float         display_scale = 1.0F; // SDL_GetWindowDisplayScale
    VkExtent2D    pixels{};             // SDL_GetWindowSizeInPixels
};

// Follows the window across displays. Every surface event asks for a
// swapchain rebuild: a display change can keep the pixel size and still
// change the surface's capabilities (another GPU, another layer scale), so
// the capabilities, extent and scale are always queried again. A display or
// scale change also produces one log line naming the display and scale.
class DisplayWatch {
public:
    struct Outcome {
        bool                       rebuild_swapchain = false;
        std::optional<std::string> log_line; // "[rhi] ..." when display or scale changed
    };

    // The display the window starts on (no log line).
    void reset(const WindowDisplay& now) { last_ = now; }
    [[nodiscard]] Outcome on_event(SurfaceEventKind kind, const WindowDisplay& now);
    [[nodiscard]] const std::optional<WindowDisplay>& last() const { return last_; }

private:
    std::optional<WindowDisplay> last_;
};

// The rebuild the frame loop owes the swapchain, and whether presentation is
// paused on a zero-extent surface.
class SurfaceHealth {
public:
    enum class Step : std::uint8_t { none, rebuild_swapchain, rebuild_surface };

    // A surface recreated this many times in a row without a frame presented
    // in between is not coming back: the loop stops instead of spinning.
    static constexpr std::uint32_t k_max_surface_rebuilds = 3;

    void request_swapchain() { swapchain_wanted_ = true; }
    void request_surface() { surface_wanted_ = true; }

    // The step due before the next frame. `requested` is the window pixel
    // extent the swapchain was built for, `window` the window's current one;
    // a mismatch (a size or density change without an event) is a rebuild.
    // While paused the swapchain is rebuilt (its surface re-queried) each
    // frame until the extent is non-zero.
    [[nodiscard]] Step pending(VkExtent2D requested, VkExtent2D window) const;

    // A swapchain rebuild finished: `zero_extent` when the surface reported
    // 0x0 and no swapchain exists (paused).
    void swapchain_rebuilt(bool zero_extent);
    // A surface rebuild finished (the swapchain rebuild follows). False when
    // the surface was lost again too many times in a row (give up).
    [[nodiscard]] bool surface_rebuilt();
    // A frame was presented: the surface works again.
    void presented() { surface_rebuilds_ = 0; }
    // vkQueuePresentKHR's result, booked: a present that reached the screen
    // (SUCCESS, or SUBOPTIMAL, which still presented) resets the surface-loss
    // count; SUBOPTIMAL / OUT_OF_DATE request a swapchain rebuild and
    // SURFACE_LOST a surface rebuild. Returns the verdict (fault: stop).
    PresentVerdict after_present(VkResult result);

    [[nodiscard]] bool paused() const { return paused_; }
    [[nodiscard]] std::uint32_t consecutive_surface_rebuilds() const { return surface_rebuilds_; }

private:
    bool          swapchain_wanted_ = false;
    bool          surface_wanted_ = false;
    bool          paused_ = false;
    std::uint32_t surface_rebuilds_ = 0;
};

} // namespace quat::app
