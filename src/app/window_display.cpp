#include "app/window_display.hpp"

#include <cstdint>

#include <SDL3/SDL.h>

namespace quat::app {

std::optional<SurfaceEventKind> surface_event_kind(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: return SurfaceEventKind::pixel_size_changed;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED: return SurfaceEventKind::display_changed;
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: return SurfaceEventKind::display_scale_changed;
    default: return std::nullopt;
    }
}

WindowDisplay query_window_display(SDL_Window* window) {
    WindowDisplay out;
    const SDL_DisplayID id = SDL_GetDisplayForWindow(window);
    out.display_id = static_cast<std::uint32_t>(id);
    if (id != 0) {
        if (const char* name = SDL_GetDisplayName(id); name != nullptr) out.display_name = name;
    }
    out.pixel_density = SDL_GetWindowPixelDensity(window);
    out.display_scale = SDL_GetWindowDisplayScale(window);
    int w = 0;
    int h = 0;
    (void)SDL_GetWindowSizeInPixels(window, &w, &h);
    out.pixels = {static_cast<std::uint32_t>(w < 0 ? 0 : w),
                  static_cast<std::uint32_t>(h < 0 ? 0 : h)};
    return out;
}

} // namespace quat::app
