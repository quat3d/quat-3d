#include "mouse_look.hpp"

#include <cfloat>
#include <cstddef>

#include <SDL3/SDL.h>
#include <imgui.h>

namespace engine::editor {
namespace {

constexpr int k_look_flags = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;

} // namespace

void LookInputFilter::begin() {
    active_ = true;
    held_.reset();
    drop_text_ = false;
}

void LookInputFilter::end(std::span<const bool> keyboard) {
    active_ = false;
    held_.reset();
    for (std::size_t i = 0; i < keyboard.size() && i < held_.size(); ++i) {
        if (keyboard[i]) held_.set(i);
    }
    drop_text_ = false;
}

bool LookInputFilter::reaches_ui(const SDL_Event& event) {
    if (active_) {
        switch (event.type) {
        case SDL_EVENT_MOUSE_BUTTON_UP: return event.button.button != SDL_BUTTON_RIGHT;
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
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
    if (held_.none()) return true;
    const auto scancode = [&] { return static_cast<std::size_t>(event.key.scancode); };
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
        if (scancode() < held_.size() && held_.test(scancode())) {
            // SDL_GetKeyboardState already counts queued events, so a key
            // pressed in the release frame reads as held: only its autorepeat
            // is a stale key; a fresh press clears the bit and reaches the UI.
            if (event.key.repeat) {
                drop_text_ = true; // its repeated character follows
                return false;
            }
            held_.reset(scancode());
        }
        drop_text_ = false;
        return true;
    case SDL_EVENT_KEY_UP:
        if (scancode() < held_.size()) held_.reset(scancode());
        return true; // a release ImGui does not hold is harmless
    case SDL_EVENT_TEXT_INPUT:
        if (drop_text_) {
            drop_text_ = false;
            return false;
        }
        return true;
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
