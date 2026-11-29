// FlyCamera's SDL event handling (mouse look), kept with the app's SDL code
// so the rest of FlyCamera stays window-free (game_world, tests).

#include <SDL3/SDL.h>

#include "app/fly_camera.hpp"

namespace quat::app {

void FlyCamera::handle_event(const SDL_Event& event, SDL_Window* window, bool accept_clicks) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        // Camera input belongs to the Viewport panel; clicks anywhere else
        // are the UI's.
        if (!accept_clicks) break;
        if (event.button.button == SDL_BUTTON_RIGHT) {
            looking_ = true;
            SDL_SetWindowRelativeMouseMode(window, true);
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button == SDL_BUTTON_RIGHT) {
            looking_ = false;
            SDL_SetWindowRelativeMouseMode(window, false);
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (looking_) {
            look_dx_ += event.motion.xrel;
            look_dy_ += event.motion.yrel;
        }
        break;
    default:
        break;
    }
}

} // namespace quat::app
