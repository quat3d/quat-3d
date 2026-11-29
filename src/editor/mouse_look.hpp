#pragma once

// Fly-look mouse capture (issue #235). While the right mouse button flies the
// viewport camera, the mouse belongs to the camera: ImGui must see no mouse
// position, motion, buttons or hover (otherwise the hidden cursor sweeps
// across panels, highlighting them and opening tooltips), and the keyboard
// goes to the camera (WASD), not to a focused widget.
//
// Two layers do that: event_reaches_ui() keeps mouse and keyboard events away
// from the SDL3 backend, and begin_mouse_look() sets ImGuiConfigFlags_NoMouse
// for the look, because the backend also polls the global mouse position
// every frame on its own. end_mouse_look() hands the mouse back at the point
// the look began (the cursor is warped there, as DCC tools do).

union SDL_Event;
struct ImGuiIO;

namespace engine::editor {

// Whether `event` is forwarded to ImGui. During a look (`mouse_look`):
// no mouse (motion, buttons, wheel) and no keyboard / text events; window,
// display and quit events always pass. Outside a look everything passes.
[[nodiscard]] bool event_reaches_ui(const SDL_Event& event, bool mouse_look);

// Takes the mouse from ImGui: NoMouse + NoMouseCursorChange, the mouse moved
// off every window so hover ends at once, and the key and mouse state
// released (a key held when the look began must not stay down in ImGui).
// Returns the two flags' previous state for end_mouse_look().
[[nodiscard]] int begin_mouse_look(ImGuiIO& io);
// Gives the mouse back with the cursor at (`x`, `y`) in window coordinates.
void end_mouse_look(ImGuiIO& io, int saved_flags, float x, float y);

} // namespace engine::editor
