#pragma once

// DeviceInjection — synthetic device input for playtests (issue #276): keys,
// mouse buttons / motion / position / wheel and gamepad buttons / axes that
// read as held (or moved) for a number of frames, as if a player used the
// device. The remote `input.inject_device` method fills it; the application
// overlays it on each frame's sampled DeviceState with apply(), after SDL
// sampling and before actions and scripts read the state.
//
// apply() writes into the state the sampler keeps, so begin_frame() carries
// the injected bits into the *_prev sets like real input: a key injected for
// N frames reads "pressed" on the first, held for N, and "released" on the
// frame after (or after clear()). Plain data, no SDL.

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "engine/input/device_state.hpp"

namespace engine::input {

class DeviceInjection {
public:
    enum class Source : std::uint8_t {
        key,            // index: USB HID usage; value.x != 0 holds it
        mouse_button,   // index: DeviceState mouse button
        mouse_delta,    // value: added to mouse_delta each frame
        mouse_position, // value: replaces mouse_position
        mouse_wheel,    // value.x: added to mouse_wheel each frame
        gamepad_button, // index: SDL gamepad button; value.x != 0 holds it
        gamepad_axis,   // index: SDL gamepad axis; value.x replaces it
    };

    // Most injections live at once (each source + index is one).
    static constexpr std::size_t k_max_entries = 256;

    // Drives `source` (`index` where the source has one) to `value` for the
    // next `frames` apply() calls, replacing an earlier injection of the
    // same source and index. False when the table is full.
    bool inject(Source source, std::size_t index, glm::vec2 value, int frames);

    // Forgets every injection (the next frame reads the real devices again).
    void clear() { entries_.clear(); }
    // Forgets the injections of one device: keyboard (key), mouse (mouse_*)
    // or gamepad (gamepad_*).
    enum class Device : std::uint8_t { keyboard, mouse, gamepad };
    void clear(Device device);

    // Overlays the live injections on `state` and counts their frames down.
    // A gamepad injection makes the gamepad read as connected; a keyboard /
    // mouse injection clears keyboard_blocked / pointer_blocked for that
    // frame, so UI focus (an editor text field) does not swallow it.
    void apply(DeviceState& state);

    [[nodiscard]] std::size_t active() const { return entries_.size(); }
    [[nodiscard]] static Device device_of(Source source);

private:
    struct Entry {
        Source      source = Source::key;
        std::size_t index = 0;
        glm::vec2   value{0.0F};
        int         frames = 0;
    };
    std::vector<Entry> entries_;
};

} // namespace engine::input
