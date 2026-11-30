// input.inject_device (issue #276): device-level input injection, so scripts
// that read raw keys, mouse motion or gamepad sticks (input.key,
// input.mouse_delta, input.gamepad_axis, ...) can be playtested over remote
// control. Fills the application's input::DeviceInjection, which the frame
// overlays on the sampled DeviceState. See docs/remote-control.md.

#include <cmath>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/input/device_injection.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

using input::DeviceInjection;
using Source = DeviceInjection::Source;

constexpr int   k_max_frames = 36000;
constexpr float k_max_motion = 1.0e5F; // pixels per frame / wheel steps

// What one request drives.
struct Target {
    Source      source = Source::key;
    std::size_t index = 0;
    std::string field; // "key" / "button" / "axis"
    std::string name;  // as given
};

[[nodiscard]] std::optional<DeviceInjection::Device> device_from_name(std::string_view name) {
    if (name == "keyboard") return DeviceInjection::Device::keyboard;
    if (name == "mouse") return DeviceInjection::Device::mouse;
    if (name == "gamepad") return DeviceInjection::Device::gamepad;
    return std::nullopt;
}

[[nodiscard]] std::expected<Target, RpcError> read_target(DeviceInjection::Device device,
                                                          const std::string& key,
                                                          const std::string& button,
                                                          const std::string& axis) {
    const int given = static_cast<int>(!key.empty()) + static_cast<int>(!button.empty()) +
                      static_cast<int>(!axis.empty());
    switch (device) {
    case DeviceInjection::Device::keyboard: {
        if (!button.empty() || !axis.empty() || key.empty()) {
            return bad_params("keyboard: give `key` (a key name such as \"space\", \"w\" or \"f1\"), "
                              "not button or axis");
        }
        const auto k = input::key_from_name(key);
        if (!k) {
            return bad_params("key: unknown key '" + key +
                              "' (a-z, 0-9, f1-f12, space, enter, escape, tab, shift, ctrl, alt, "
                              "up, down, left, right, ... — docs/input.md lists them)");
        }
        return Target{Source::key, *k, "key", key};
    }
    case DeviceInjection::Device::mouse: {
        if (!key.empty() || given != 1) {
            return bad_params("mouse: give exactly one of `button` (left, middle, right, x1, x2) or "
                              "`axis` (delta, position, wheel)");
        }
        if (!button.empty()) {
            const auto b = input::mouse_button_from_name(button);
            if (!b) return bad_params("button: unknown mouse button '" + button + "' (left, middle, right, x1, x2)");
            return Target{Source::mouse_button, *b, "button", button};
        }
        if (axis == "delta") return Target{Source::mouse_delta, 0, "axis", axis};
        if (axis == "position") return Target{Source::mouse_position, 0, "axis", axis};
        if (axis == "wheel") return Target{Source::mouse_wheel, 0, "axis", axis};
        return bad_params("axis: unknown mouse axis '" + axis + "' (delta, position, wheel)");
    }
    case DeviceInjection::Device::gamepad: {
        if (!key.empty() || given != 1) {
            return bad_params("gamepad: give exactly one of `button` (south, east, west, north, start, "
                              "...) or `axis` (left_x, left_y, right_x, right_y, left_trigger, "
                              "right_trigger)");
        }
        if (!button.empty()) {
            const auto b = input::gamepad_button_from_name(button);
            if (!b) {
                return bad_params("button: unknown gamepad button '" + button +
                                  "' (south/a, east/b, west/x, north/y, back, guide, start, "
                                  "left_stick, right_stick, left_shoulder, right_shoulder, dpad_up, "
                                  "dpad_down, dpad_left, dpad_right, ...)");
            }
            return Target{Source::gamepad_button, *b, "button", button};
        }
        const auto a = input::gamepad_axis_from_name(axis);
        if (!a) {
            return bad_params("axis: unknown gamepad axis '" + axis +
                              "' (left_x, left_y, right_x, right_y, left_trigger, right_trigger)");
        }
        return Target{Source::gamepad_axis, *a, "axis", axis};
    }
    }
    return bad_params("device: expected keyboard, mouse or gamepad");
}

// The injected value for `t`, from `value` (null: a button's default, true).
[[nodiscard]] std::expected<glm::vec2, RpcError> read_value(const Target& t, const Json* value) {
    switch (t.source) {
    case Source::key:
    case Source::mouse_button:
    case Source::gamepad_button: {
        bool held = true;
        if (value != nullptr && !core::JsonFields::read_bool(*value, held)) {
            return bad_params("value: expected true (held) or false (released) for a " + t.field);
        }
        return glm::vec2(held ? 1.0F : 0.0F, 0.0F);
    }
    case Source::mouse_delta:
    case Source::mouse_position: {
        glm::vec2 v(0.0F);
        const bool ok = value != nullptr && value->is_array() && value->size() == 2 &&
                        core::JsonFields::read_float((*value)[0], v.x) &&
                        core::JsonFields::read_float((*value)[1], v.y) &&
                        std::abs(v.x) <= k_max_motion && std::abs(v.y) <= k_max_motion;
        if (!ok) {
            return bad_params("value: expected [x, y] in window coordinates for the mouse " + t.name +
                              " (|x|, |y| <= 100000)");
        }
        return v;
    }
    case Source::mouse_wheel: {
        float steps = 0.0F;
        if (value == nullptr || !core::JsonFields::read_float(*value, steps) || std::abs(steps) > k_max_motion) {
            return bad_params("value: expected a number of wheel steps per frame (+ away from the user)");
        }
        return glm::vec2(steps, 0.0F);
    }
    case Source::gamepad_axis: {
        const bool trigger = t.name == "left_trigger" || t.name == "right_trigger";
        const float lo = trigger ? 0.0F : -1.0F;
        float v = 0.0F;
        if (value == nullptr || !core::JsonFields::read_float(*value, v) || v < lo || v > 1.0F) {
            return bad_params("value: expected a number in [" + std::string(trigger ? "0" : "-1") +
                              ", 1] for gamepad axis " + t.name +
                              (trigger ? "" : " (sticks: y down is positive, as SDL reports)"));
        }
        return glm::vec2(v, 0.0F);
    }
    }
    return glm::vec2(0.0F);
}

[[nodiscard]] Json value_json(const Target& t, glm::vec2 v) {
    switch (t.source) {
    case Source::key:
    case Source::mouse_button:
    case Source::gamepad_button: return v.x != 0.0F;
    case Source::mouse_delta:
    case Source::mouse_position: return Json::array({v.x, v.y});
    case Source::mouse_wheel:
    case Source::gamepad_axis: return v.x;
    }
    return nullptr;
}

// {device, key? | button? | axis?, value?, frames?=1} or {clear: true, device?}.
RpcResult input_inject_device(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    std::string device_name;
    std::string key;
    std::string button;
    std::string axis;
    bool clear = false;
    int frames = 1;
    f.string("device", device_name, 16).string("key", key, 32).string("button", button, 32);
    f.string("axis", axis, 32).boolean("clear", clear).integer("frames", frames, 1, k_max_frames);
    const Json* value = f.raw("value");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (ctx.services.device_input == nullptr) return unavailable("device input injection");
    DeviceInjection& injection = *ctx.services.device_input;

    std::optional<DeviceInjection::Device> device;
    if (!device_name.empty()) {
        device = device_from_name(device_name);
        if (!device) return bad_params("device: unknown device '" + device_name + "' (keyboard, mouse, gamepad)");
    }
    if (clear) {
        if (!key.empty() || !button.empty() || !axis.empty() || value != nullptr || params.contains("frames")) {
            return bad_params("clear: give only `clear` (and optionally `device`), not key, button, axis, "
                              "value or frames");
        }
        const std::size_t before = injection.active();
        if (device) {
            injection.clear(*device);
        } else {
            injection.clear();
        }
        Json out{{"cleared", before - injection.active()}, {"active", injection.active()}};
        if (device) out["device"] = device_name;
        return out;
    }
    if (!device) return bad_params("device: required (keyboard, mouse or gamepad), or give clear: true");

    auto target = read_target(*device, key, button, axis);
    if (!target) return std::unexpected(target.error());
    auto v = read_value(*target, value);
    if (!v) return std::unexpected(v.error());
    if (!injection.inject(target->source, target->index, *v, frames)) {
        return rpc_fail(rpc_code::failed, "too many injections at once (at most " +
                                              std::to_string(DeviceInjection::k_max_entries) +
                                              "); clear some first");
    }
    return Json{{"device", device_name},
                {target->field, target->name},
                {"value", value_json(*target, *v)},
                {"frames", frames},
                {"active", injection.active()}};
}

} // namespace

void register_input_device_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("input.inject_device",
                      "Hold a key / button or move a mouse or gamepad axis for some frames, as raw "
                      "device input: {device: keyboard|mouse|gamepad, key? | button? | axis?, "
                      "value?, frames?=1} or {clear: true, device?}.",
                      [ctx](const Json& p) { return input_inject_device(*ctx, p); });
}

} // namespace engine::remote::world
