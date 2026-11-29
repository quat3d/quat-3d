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
        if (event.button.button == SDL_BUTTON_RIGHT && !looking_) {
            looking_ = true;
            look_anchor_ = {event.button.x, event.button.y};
            SDL_SetWindowRelativeMouseMode(window, true);
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button == SDL_BUTTON_RIGHT && looking_) end_look(window, true);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        // Alt-Tab mid-look: the button-up goes to another window. The cursor
        // stays where it is: warping it would move the pointer inside the
        // application now in front.
        if (looking_) end_look(window, false);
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

void FlyCamera::end_look(SDL_Window* window, bool restore_cursor) {
    looking_ = false;
    SDL_SetWindowRelativeMouseMode(window, false);
    // The cursor comes back where the look began (#235), not wherever the
    // hidden cursor drifted to (or the window centre).
    if (restore_cursor) SDL_WarpMouseInWindow(window, look_anchor_[0], look_anchor_[1]);
}

void route_look_event(FlyCamera& camera, LookUi* ui, const SDL_Event& event, SDL_Window* window,
                      bool accept_clicks) {
    const bool was_looking = camera.looking();
    switch (event.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        camera.handle_event(event, window, accept_clicks);
        break;
    default:
        break;
    }
    if (ui == nullptr) return;
    const auto anchor = camera.look_anchor();
    if (camera.looking()) ui->set_mouse_look(true, anchor[0], anchor[1]);
    ui->process_event(event);
    if (was_looking && !camera.looking()) ui->set_mouse_look(false, anchor[0], anchor[1]);
}

} // namespace quat::app
