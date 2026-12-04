// A14.3 (#336): Lua access to an animation state machine's parameters and
// state (e:anim_param / e:set_anim_param / e:anim_state / e:set_anim_state)
// and to the scene's audio bus mix (audio.mix / audio.set_bus).

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/scene/anim_state_machine.hpp"
#include "engine/scene/audio_mix.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using namespace engine::scene;

TEST_F(ScriptTest, AnimationParametersFromLua) {
    write("driver.lua", R"(
        function on_start(self)
            local e = self.entity
            print("speed", e:anim_param("speed"))
            e:set_anim_param("speed", 2.5)
            e:set_anim_param("armed", true)
            print("set", e:anim_param("speed"), e:anim_param("armed"))
            print("state", e:anim_state())
            e:set_anim_state("run")
            local ok, err = pcall(e.set_anim_param, e, "height", 1)
            print("undeclared", ok, err)
            ok, err = pcall(e.set_anim_param, e, "speed", "fast")
            print("type", ok, err)
            ok, err = pcall(e.set_anim_state, e, "fly")
            print("state?", ok, err)
        end
    )");
    const entt::entity e = scripted("hero", "driver.lua");
    scene.registry().emplace<Animator>(e); // lenient load: clips may come later
    ASSERT_TRUE(apply_component(scene.registry(), e, "anim_state_machine",
                                {{"states", {{{"name", "idle"}, {"clip", "#0"}}, {{"name", "run"}, {"clip", "#1"}}}},
                                 {"parameters", {{"speed", 0}, {"armed", 0}}}},
                                false)
                    .has_value());
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "speed\t0.0")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "set\t2.5\t1.0"));
    EXPECT_TRUE(has_line(log, "state\tnil"));
    EXPECT_TRUE(has_line(log, "undeclared\tfalse\tset_anim_param: no parameter 'height' (declared: armed, speed)"));
    EXPECT_TRUE(has_line(log, "type\tfalse\tset_anim_param: value must be a number or a boolean"));
    EXPECT_TRUE(has_line(log, "state?\tfalse\tset_anim_state: no state 'fly'"));
    const auto& sm = scene.registry().get<AnimStateMachineComponent>(e);
    EXPECT_EQ(sm.current, "run");
    EXPECT_FLOAT_EQ(find_parameter(sm, "speed")->value, 2.5F);
}

TEST_F(ScriptTest, AnimationCallsNeedAMachine) {
    write("bare.lua", R"(
        function on_start(self)
            local ok, err = pcall(self.entity.anim_param, self.entity, "speed")
            print("bare", ok, err)
        end
    )");
    (void)scripted("bare", "bare.lua");
    start();
    frames();
    EXPECT_TRUE(has_line(script_log(), "anim_state_machine")) << ::testing::PrintToString(script_log());
}

TEST_F(ScriptTest, AudioMixFromLua) {
    write("mixer.lua", R"(
        function on_start(self)
            print("music", audio.mix().music.volume)
            local b = audio.set_bus("music", { volume = 0.5 })
            print("set", b.volume, b.muted)
            audio.set_bus("sfx", { muted = true })
            local ok, err = pcall(audio.set_bus, "voice", { volume = 1 })
            print("bus", ok, err ~= nil and string.find(err, "voice") ~= nil)
            ok, err = pcall(audio.set_bus, "music", { volume = 9 })
            print("range", ok)
        end
    )");
    (void)scripted("mixer", "mixer.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "music\t1.0")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "set\t0.5\tfalse"));
    EXPECT_TRUE(has_line(log, "bus\tfalse\ttrue"));
    EXPECT_TRUE(has_line(log, "range\tfalse"));
    const AudioMix mix = audio_mix(scene.registry());
    EXPECT_FLOAT_EQ(mix.gain(engine::audio::AudioBus::music), 0.5F);
    EXPECT_FLOAT_EQ(mix.gain(engine::audio::AudioBus::sfx), 0.0F);
}

} // namespace
} // namespace quat::test
