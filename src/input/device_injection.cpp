#include "engine/input/device_injection.hpp"

#include <algorithm>

namespace engine::input {

DeviceInjection::Device DeviceInjection::device_of(Source source) {
    switch (source) {
    case Source::key: return Device::keyboard;
    case Source::mouse_button:
    case Source::mouse_delta:
    case Source::mouse_position:
    case Source::mouse_wheel: return Device::mouse;
    case Source::gamepad_button:
    case Source::gamepad_axis: return Device::gamepad;
    }
    return Device::keyboard;
}

bool DeviceInjection::inject(Source source, std::size_t index, glm::vec2 value, int frames) {
    if (frames <= 0) return true;
    for (Entry& e : entries_) {
        if (e.source == source && e.index == index) {
            e.value = value;
            e.frames = frames;
            return true;
        }
    }
    if (entries_.size() >= k_max_entries) return false;
    entries_.push_back({source, index, value, frames});
    return true;
}

void DeviceInjection::clear(Device device) {
    std::erase_if(entries_, [device](const Entry& e) { return device_of(e.source) == device; });
}

void DeviceInjection::apply(DeviceState& state) {
    for (Entry& e : entries_) {
        // Injected input is meant to be read: while a keyboard / mouse
        // injection is live, a UI that holds the keyboard or the pointer (an
        // editor text field, a panel under the cursor) does not swallow it.
        if (device_of(e.source) == Device::keyboard) state.keyboard_blocked = false;
        if (device_of(e.source) == Device::mouse) state.pointer_blocked = false;
        const bool held = e.value.x != 0.0F;
        switch (e.source) {
        case Source::key:
            if (e.index < DeviceState::key_count) state.keys.set(e.index, held);
            break;
        case Source::mouse_button:
            if (e.index < DeviceState::mouse_button_count) state.mouse.set(e.index, held);
            break;
        case Source::mouse_delta: state.mouse_delta += e.value; break;
        case Source::mouse_position: state.mouse_position = e.value; break;
        case Source::mouse_wheel: state.mouse_wheel += e.value.x; break;
        case Source::gamepad_button:
            if (e.index < DeviceState::gamepad_button_count) state.gamepad.set(e.index, held);
            state.gamepad_connected = true;
            break;
        case Source::gamepad_axis:
            if (e.index < DeviceState::gamepad_axis_count) state.gamepad_axes[e.index] = e.value.x;
            state.gamepad_connected = true;
            break;
        }
        --e.frames;
    }
    std::erase_if(entries_, [](const Entry& e) { return e.frames <= 0; });
}

} // namespace engine::input
