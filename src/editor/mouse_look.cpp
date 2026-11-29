#include "editor/mouse_look.hpp"

#include <cfloat>

#include <SDL3/SDL.h>
#include <imgui.h>

namespace engine::editor {
namespace {

constexpr int k_look_flags = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;

} // namespace

bool event_reaches_ui(const SDL_Event& event, bool mouse_look) {
    if (!mouse_look) return true;
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
        return false;
    default:
        return true;
    }
}

int begin_mouse_look(ImGuiIO& io) {
    const int saved = io.ConfigFlags & k_look_flags;
    io.ConfigFlags |= k_look_flags;
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); // off every window: hover ends now
    io.ClearInputKeys();
    io.ClearInputMouse();
    return saved;
}

void end_mouse_look(ImGuiIO& io, int saved_flags, float x, float y) {
    io.ConfigFlags = (io.ConfigFlags & ~k_look_flags) | (saved_flags & k_look_flags);
    io.AddMousePosEvent(x, y);
}

} // namespace engine::editor
