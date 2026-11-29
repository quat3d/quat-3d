#pragma once

// Fly-look mouse capture (issue #235). While the right mouse button flies the
// viewport camera, the mouse belongs to the camera: ImGui must see no mouse
// position, motion, buttons or hover (otherwise the hidden cursor sweeps
// across panels, highlighting them and opening tooltips), and the keyboard
// goes to the camera (WASD), not to a focused widget.
//
// Two layers do that: LookInputFilter keeps mouse and keyboard events away
// from the SDL3 backend, and begin_mouse_look() sets ImGuiConfigFlags_NoMouse
// for the look, because the backend also polls the global mouse position
// every frame on its own. end_mouse_look() hands the mouse back at the point
// the look began (the cursor is warped there, as DCC tools do).

#include <bitset>
#include <span>

union SDL_Event;
struct ImGuiIO;

namespace engine::editor {

// Which SDL events reach ImGui around a look.
//
// During a look: no mouse motion, wheel, keyboard or text, and no presses;
// the right button's release stays off the UI too (a context menu opens on
// release). Other buttons' releases pass: ImGui holds none of them down (the
// look cleared its mouse state), and the SDL3 backend must see them to clear
// its own button bits (otherwise it keeps the mouse captured).
//
// After a look: keys still held when it ended (WASD / Q / E while flying)
// were released in ImGui when the look began. Their autorepeat key-downs
// would arrive as fresh presses (W/E/R switch the gizmo) and their repeated
// text as typing, so both stay off the UI until the key is released. Only
// repeats are dropped: SDL_GetKeyboardState already includes queued events,
// so a key first pressed in the release frame reads as held, and its
// non-repeat KEY_DOWN is a real press that clears the mark and passes.
class LookInputFilter {
public:
    static constexpr int k_scancodes = 512; // SDL_SCANCODE_COUNT

    void begin();
    // `keyboard`: SDL_GetKeyboardState, indexed by scancode.
    void end(std::span<const bool> keyboard);
    [[nodiscard]] bool active() const { return active_; }
    // Whether `event` goes on to ImGui; updates the held-key state.
    [[nodiscard]] bool reaches_ui(const SDL_Event& event);

private:
    bool                    active_ = false;
    std::bitset<k_scancodes> held_; // held across the end of the look
    bool                    drop_text_ = false; // the next TEXT_INPUT is a dropped key's
};

// Takes the mouse from ImGui: NoMouse + NoMouseCursorChange, the mouse moved
// off every window so hover ends at once, and the key and mouse state
// released (a key held when the look began must not stay down in ImGui).
// Returns the two flags' previous state for end_mouse_look().
[[nodiscard]] int begin_mouse_look(ImGuiIO& io);
// Gives the mouse back with the cursor at (`x`, `y`) in window coordinates.
void end_mouse_look(ImGuiIO& io, int saved_flags, float x, float y);

} // namespace engine::editor
