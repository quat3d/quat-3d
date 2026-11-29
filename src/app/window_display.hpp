#pragma once

// The SDL side of SurfaceHealth / DisplayWatch (issue #234): which window
// events concern the presentation surface, and where the window is now.

#include <optional>

#include "app/surface_health.hpp"

union SDL_Event;
struct SDL_Window;

namespace quat::app {

// The surface event `event` is, or nullopt for any other event.
[[nodiscard]] std::optional<SurfaceEventKind> surface_event_kind(const SDL_Event& event);

// The window's display (id and name), pixel density, display scale and size
// in pixels.
[[nodiscard]] WindowDisplay query_window_display(SDL_Window* window);

} // namespace quat::app
