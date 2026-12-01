// input.inject_device (issue #276) and input::DeviceInjection: raw device
// input injected over remote control reads like real input — the same
// pressed / held / released edges, cleared deterministically — including to
// a gameplay script.

#include <string>

#include <gtest/gtest.h>

#include "engine/input/device_injection.hpp"
#include "engine/input/device_state.hpp"
#include "engine/remote/rpc_server.hpp"
#include "engine/remote/world_commands.hpp"
#include "engine/script/script_input.hpp"
#include "remote/world_fixture.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

namespace rc = engine::remote::rpc_code;
using engine::input::DeviceInjection;
using engine::input::DeviceState;

// What InputSampler::sample() does to a frame with no real input: every held
// bit, the pointer and the gamepad are re-read (here: nothing held).
void sample_idle(DeviceState& s) {
    s.keys.reset();
    s.mouse.reset();
    s.mouse_position = glm::vec2(0.0F);
    s.gamepad.reset();
    s.gamepad_axes.fill(0.0F);
    s.gamepad_connected = false;
}

// One application frame: begin_frame, sample, then the injection overlay.
void frame(DeviceState& s, DeviceInjection& injection) {
    s.begin_frame();
    sample_idle(s);
    injection.apply(s);
}

TEST(DeviceInjection, EdgesMatchRealInput) {
    DeviceInjection inj;
    DeviceState s;
    const std::size_t space = *engine::input::key_from_name("space");
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::key, space, {1.0F, 0.0F}, 2));
    frame(s, inj);
    EXPECT_TRUE(s.keys.test(space));
    EXPECT_FALSE(s.keys_prev.test(space)) << "first frame: pressed";
    frame(s, inj);
    EXPECT_TRUE(s.keys.test(space));
    EXPECT_TRUE(s.keys_prev.test(space)) << "second frame: held";
    frame(s, inj);
    EXPECT_FALSE(s.keys.test(space));
    EXPECT_TRUE(s.keys_prev.test(space)) << "third frame: released";
    EXPECT_EQ(inj.active(), 0U);

    // Motion adds each frame; position and axes replace; a gamepad
    // injection connects the gamepad.
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::mouse_delta, 0, {3.0F, -2.0F}, 2));
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::mouse_position, 0, {100.0F, 50.0F}, 1));
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::mouse_wheel, 0, {1.0F, 0.0F}, 1));
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::gamepad_axis, 4, {0.75F, 0.0F}, 1));
    frame(s, inj);
    EXPECT_EQ(s.mouse_delta, glm::vec2(3.0F, -2.0F));
    EXPECT_EQ(s.mouse_position, glm::vec2(100.0F, 50.0F));
    EXPECT_FLOAT_EQ(s.mouse_wheel, 1.0F);
    EXPECT_TRUE(s.gamepad_connected);
    EXPECT_FLOAT_EQ(s.gamepad_axes[4], 0.75F);
    frame(s, inj);
    EXPECT_EQ(s.mouse_delta, glm::vec2(3.0F, -2.0F));
    EXPECT_FLOAT_EQ(s.mouse_wheel, 0.0F);
    EXPECT_FALSE(s.gamepad_connected);
    frame(s, inj);
    EXPECT_EQ(s.mouse_delta, glm::vec2(0.0F));

    // Re-injecting replaces; clear(device) only forgets that device; a
    // cleared key reads released on the next frame.
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::key, space, {1.0F, 0.0F}, 100));
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::key, space, {1.0F, 0.0F}, 5));
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::gamepad_button, 0, {1.0F, 0.0F}, 5));
    EXPECT_EQ(inj.active(), 2U);
    frame(s, inj);
    inj.clear(DeviceInjection::Device::gamepad);
    EXPECT_EQ(inj.active(), 1U);
    inj.clear();
    frame(s, inj);
    EXPECT_FALSE(s.keys.test(space));
    EXPECT_TRUE(s.keys_prev.test(space));

    // UI focus does not swallow injected input (review of #286): a live
    // keyboard injection lifts keyboard_blocked, a mouse one pointer_blocked.
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::key, space, {1.0F, 0.0F}, 1));
    s.begin_frame();
    sample_idle(s);
    s.keyboard_blocked = true;
    s.pointer_blocked = true;
    inj.apply(s);
    EXPECT_FALSE(s.keyboard_blocked);
    EXPECT_TRUE(s.pointer_blocked) << "no mouse injection: the pointer stays blocked";
    ASSERT_TRUE(inj.inject(DeviceInjection::Source::mouse_delta, 0, {1.0F, 0.0F}, 1));
    s.keyboard_blocked = true;
    inj.apply(s);
    EXPECT_TRUE(s.keyboard_blocked) << "the key injection expired";
    EXPECT_FALSE(s.pointer_blocked);

    // The table is bounded.
    for (std::size_t i = 0; i < DeviceInjection::k_max_entries; ++i) {
        ASSERT_TRUE(inj.inject(DeviceInjection::Source::key, i, {1.0F, 0.0F}, 1));
    }
    EXPECT_FALSE(inj.inject(DeviceInjection::Source::key, 300, {1.0F, 0.0F}, 1));
}

class WorldInputDevice : public WorldCommands {
protected:
    DeviceInjection injection;
    DeviceState     state;

    void SetUp() override {
        services.device_input = &injection;
        register_commands();
    }
    void step() { frame(state, injection); }
};

TEST_F(WorldInputDevice, InjectsEveryDevice) {
    Json out = ok("input.inject_device", {{"device", "keyboard"}, {"key", "w"}, {"frames", 3}});
    EXPECT_EQ(out["key"], "w");
    EXPECT_EQ(out["value"], true);
    EXPECT_EQ(out["frames"], 3);
    EXPECT_EQ(out["active"], 1);
    out = ok("input.inject_device", {{"device", "mouse"}, {"button", "right"}});
    EXPECT_EQ(out["button"], "right");
    out = ok("input.inject_device", {{"device", "mouse"}, {"axis", "delta"}, {"value", {12, -4}}});
    EXPECT_EQ(out["value"], Json::array({12.0, -4.0}));
    ok("input.inject_device", {{"device", "mouse"}, {"axis", "position"}, {"value", {640, 360}}});
    ok("input.inject_device", {{"device", "mouse"}, {"axis", "wheel"}, {"value", -2}});
    ok("input.inject_device", {{"device", "gamepad"}, {"button", "south"}});
    out = ok("input.inject_device", {{"device", "gamepad"}, {"axis", "left_y"}, {"value", -1}});
    EXPECT_EQ(out["active"], 7);
    step();
    EXPECT_TRUE(state.keys.test(*engine::input::key_from_name("w")));
    EXPECT_TRUE(state.mouse.test(*engine::input::mouse_button_from_name("right")));
    EXPECT_EQ(state.mouse_delta, glm::vec2(12.0F, -4.0F));
    EXPECT_EQ(state.mouse_position, glm::vec2(640.0F, 360.0F));
    EXPECT_FLOAT_EQ(state.mouse_wheel, -2.0F);
    EXPECT_TRUE(state.gamepad_connected);
    EXPECT_TRUE(state.gamepad.test(*engine::input::gamepad_button_from_name("south")));
    EXPECT_FLOAT_EQ(state.gamepad_axes[*engine::input::gamepad_axis_from_name("left_y")], -1.0F);

    // A key forced released for a frame overrides a real hold.
    ok("input.inject_device", {{"device", "keyboard"}, {"key", "w"}, {"value", false}});
    step();
    EXPECT_FALSE(state.keys.test(*engine::input::key_from_name("w")));

    out = ok("input.inject_device", {{"clear", true}, {"device", "keyboard"}});
    EXPECT_EQ(out["device"], "keyboard");
    out = ok("input.inject_device", {{"clear", true}});
    EXPECT_EQ(out["active"], 0);
    step();
    EXPECT_FALSE(state.keys.any());
}

TEST_F(WorldInputDevice, RefusesBadParameters) {
    const auto message = [this](const Json& p) { return err("input.inject_device", p, rc::invalid_params); };
    const auto has = [](const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; };
    EXPECT_TRUE(has(message(Json::object()), "device: required"));
    EXPECT_TRUE(has(message({{"device", "joystick"}, {"key", "w"}}), "unknown device"));
    EXPECT_TRUE(has(message({{"device", "keyboard"}, {"key", "hyperspace"}}), "unknown key 'hyperspace'"));
    EXPECT_TRUE(has(message({{"device", "keyboard"}, {"button", "left"}}), "give `key`"));
    EXPECT_TRUE(has(message({{"device", "mouse"}}), "exactly one of"));
    EXPECT_TRUE(has(message({{"device", "mouse"}, {"button", "left"}, {"axis", "delta"}}), "exactly one of"));
    EXPECT_TRUE(has(message({{"device", "mouse"}, {"button", "thumb"}}), "unknown mouse button"));
    EXPECT_TRUE(has(message({{"device", "mouse"}, {"axis", "tilt"}}), "unknown mouse axis"));
    EXPECT_TRUE(has(message({{"device", "mouse"}, {"axis", "delta"}}), "[x, y]"));
    EXPECT_TRUE(has(message({{"device", "mouse"}, {"axis", "delta"}, {"value", {1, 2, 3}}}), "[x, y]"));
    EXPECT_TRUE(has(message({{"device", "mouse"}, {"axis", "wheel"}, {"value", "up"}}), "wheel steps"));
    EXPECT_TRUE(has(message({{"device", "gamepad"}, {"axis", "left_x"}, {"value", 2}}), "[-1, 1]"));
    EXPECT_TRUE(has(message({{"device", "gamepad"}, {"axis", "left_trigger"}, {"value", -0.5}}), "[0, 1]"));
    EXPECT_TRUE(has(message({{"device", "gamepad"}, {"axis", "throttle"}, {"value", 0}}), "unknown gamepad axis"));
    EXPECT_TRUE(has(message({{"device", "gamepad"}, {"button", "turbo"}}), "unknown gamepad button"));
    EXPECT_TRUE(has(message({{"device", "keyboard"}, {"key", "w"}, {"value", 3}}), "true (held)"));
    EXPECT_TRUE(has(message({{"device", "keyboard"}, {"key", "w"}, {"frames", 0}}), "frames"));
    EXPECT_TRUE(has(message({{"device", "keyboard"}, {"key", "w"}, {"frames", 36001}}), "frames"));
    EXPECT_TRUE(has(message({{"clear", true}, {"key", "w"}}), "give only `clear`"));
    EXPECT_TRUE(has(message({{"device", "keyboard"}, {"key", "w"}, {"hold", true}}), "unknown field"));
    EXPECT_EQ(injection.active(), 0U) << "refused requests inject nothing";
}

TEST(WorldInputDeviceBare, UnavailableWithoutTheService) {
    engine::scene::Scene scene;
    engine::remote::RpcServer server;
    engine::remote::register_world_commands(server, scene, {});
    const auto r = server.call("input.inject_device", {{"device", "keyboard"}, {"key", "w"}});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, rc::unavailable);
}

// The issue's acceptance test: a Lua script that reads a raw key, the mouse
// delta and a gamepad stick, driven only through input.inject_device.
class ScriptInputDevice : public ScriptTest {
protected:
    engine::remote::RpcServer server;
    DeviceInjection           injection;
    engine::script::ScriptInput in;

    void SetUp() override {
        engine::remote::WorldServices services;
        services.device_input = &injection;
        engine::remote::register_world_commands(server, scene, std::move(services));
    }
    void inject(const Json& params) {
        const auto r = server.call("input.inject_device", params);
        ASSERT_TRUE(r.has_value()) << params.dump() << ": " << r.error().message;
    }
    // One application frame: sample (nothing real held), overlay, scripts.
    void tick() {
        frame(in, injection);
        frames();
    }
};

TEST_F(ScriptInputDevice, ScriptsReadInjectedDeviceInput) {
    write("raw.lua", R"(
        function on_update(self, dt)
            local dx, dy = input.mouse_delta()
            print("raw", input.key("space"), input.key_pressed("space"), input.key_released("space"),
                  dx, dy, input.gamepad_axis("left_x"))
        end
    )");
    scripted("player", "raw.lua");
    start();
    engine::script::ScriptServices services;
    services.input = &in;
    runtime->set_services(services);

    inject({{"device", "keyboard"}, {"key", "space"}, {"frames", 2}});
    inject({{"device", "mouse"}, {"axis", "delta"}, {"value", {3, -2}}});
    inject({{"device", "gamepad"}, {"axis", "left_x"}, {"value", 0.5}});
    tick();
    auto log = script_log();
    EXPECT_TRUE(has_line(log, "raw\ttrue\ttrue\tfalse\t3.0\t-2.0\t0.5")) << ::testing::PrintToString(log);
    tick();
    log = script_log();
    EXPECT_TRUE(has_line(log, "raw\ttrue\tfalse\tfalse\t0.0\t0.0\t0.0")) << ::testing::PrintToString(log);
    tick();
    log = script_log();
    EXPECT_TRUE(has_line(log, "raw\tfalse\tfalse\ttrue\t0.0\t0.0\t0.0")) << ::testing::PrintToString(log);

    // clear ends a long hold on the next frame, with a released edge.
    inject({{"device", "keyboard"}, {"key", "space"}, {"frames", 600}});
    tick();
    inject({{"clear", true}});
    tick();
    log = script_log();
    EXPECT_TRUE(has_line(log, "raw\tfalse\tfalse\ttrue")) << ::testing::PrintToString(log);
}

} // namespace
} // namespace quat::test
