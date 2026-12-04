// Animation state machines as scene data (ROADMAP A14.3, #336): the system
// enters the initial state, fires transitions on parameters and exit time
// by switching the Animator's clip, jumps to a `current` set from outside,
// and the anim_state_machine codec round-trips and refuses inconsistent
// machines. Also the scene audio mix (audio_mix.hpp): JSON, snapshots.

#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "animation/test_rig.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/scene/anim_state_machine.hpp"
#include "engine/scene/audio_mix.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_snapshot.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;
namespace anim = engine::animation;
using Clip = engine::asset::AssetHandle<anim::AnimClipAsset>;
using nlohmann::json;

constexpr float k_dt = 0.1F;

[[nodiscard]] anim::AnimClipAsset named_clip(const std::string& name) {
    anim::AnimClipAsset clip = quat::test::child_translation_clip({1.0F, 0.0F, 0.0F}); // 1 s long
    clip.name = name;
    return clip;
}

// A model root with clips idle / walk / jump and a machine over them:
// idle -> walk when speed > 0.1, walk -> idle when speed < 0.1, any -> jump
// when jump == 1, jump -> idle once the jump clip played through.
class AnimStateMachine : public ::testing::Test {
protected:
    engine::asset::AssetManager assets;
    s::Scene                    scene;
    entt::registry&             reg = scene.registry();
    entt::entity                e = reg.create();

    void SetUp() override {
        s::Animator& a = reg.emplace<s::Animator>(e);
        for (const char* name : {"idle", "walk", "jump"}) {
            a.clips.push_back(assets.load<anim::AnimClipAsset>(
                name, [n = std::string(name)](const auto&) { return named_clip(n); }));
        }
        a.clip = a.clips[0];
        ASSERT_OK(s::apply_component(reg, e, "anim_state_machine", machine(), true));
    }

    [[nodiscard]] static json machine() {
        return {{"states",
                 {{{"name", "idle"}, {"clip", "idle"}},
                  {{"name", "walk"}, {"clip", "walk"}, {"speed", 1.5}},
                  {{"name", "jump"}, {"clip", "jump"}, {"looping", false}}}},
                {"transitions",
                 {{{"from", "idle"}, {"to", "walk"}, {"when", {{{"parameter", "speed"}, {"op", ">"}, {"value", 0.1}}}},
                   {"blend", "crossfade"}, {"duration", 0.3}},
                  {{"from", "walk"}, {"to", "idle"}, {"when", {{{"parameter", "speed"}, {"op", "<"}, {"value", 0.1}}}}},
                  {{"to", "jump"}, {"when", {{{"parameter", "jump"}, {"op", "=="}, {"value", 1}}}}},
                  {{"from", "jump"}, {"to", "idle"}, {"exit_time", 1.0}}}},
                {"parameters", {{"speed", 0.0}, {"jump", 0.0}}},
                {"initial", "idle"}};
    }

    s::AnimStateMachineComponent& sm() { return reg.get<s::AnimStateMachineComponent>(e); }
    s::Animator&                  animator() { return reg.get<s::Animator>(e); }
    [[nodiscard]] std::string     clip() { return s::animator_clip_name(animator(), *clip_index()); }
    std::optional<std::size_t>    clip_index() {
        for (std::size_t i = 0; i < animator().clips.size(); ++i) {
            if (animator().clips[i].id() == animator().clip.id()) return i;
        }
        return std::nullopt;
    }
    void tick(int n = 1) {
        for (int i = 0; i < n; ++i) s::anim_state_machine_system(reg, k_dt);
    }
};

TEST_F(AnimStateMachine, EntersTheInitialStateThenFollowsItsParameters) {
    tick();
    EXPECT_EQ(sm().current, "idle");
    EXPECT_EQ(clip(), "idle");
    tick(3);
    EXPECT_EQ(sm().current, "idle") << "no condition holds";
    EXPECT_NEAR(sm().state_time, 0.3F, 1e-5F);

    ASSERT_TRUE(s::set_parameter(sm(), "speed", 2.0F));
    tick();
    EXPECT_EQ(sm().current, "walk");
    EXPECT_EQ(clip(), "walk");
    EXPECT_FLOAT_EQ(animator().speed, 1.5F);
    EXPECT_EQ(animator().blend_mode, anim::BlendMode::crossfade) << "the transition's blend";
    EXPECT_FLOAT_EQ(animator().blend_time, 0.3F);
    EXPECT_FLOAT_EQ(sm().state_time, 0.0F);

    ASSERT_TRUE(s::set_parameter(sm(), "speed", 0.0F));
    tick();
    EXPECT_EQ(sm().current, "idle");
    EXPECT_EQ(animator().blend_mode, anim::BlendMode::inertialize);
}

TEST_F(AnimStateMachine, AnyStateTransitionsFireFromEveryStateButTheirTarget) {
    tick();
    ASSERT_TRUE(s::set_parameter(sm(), "jump", 1.0F));
    tick();
    EXPECT_EQ(sm().current, "jump");
    EXPECT_FALSE(animator().looping);
    tick();
    EXPECT_EQ(sm().current, "jump") << "an any-state transition never re-enters its target";
    EXPECT_GT(sm().state_time, 0.0F);
}

TEST_F(AnimStateMachine, ExitTimeWaitsForTheClipToPlay) {
    tick();
    ASSERT_TRUE(s::set_parameter(sm(), "jump", 1.0F));
    tick();
    ASSERT_TRUE(s::set_parameter(sm(), "jump", 0.0F));
    tick(9); // 0.9 s of a 1 s clip
    EXPECT_EQ(sm().current, "jump");
    tick(2);
    EXPECT_EQ(sm().current, "idle");
}

TEST_F(AnimStateMachine, SettingCurrentJumpsThere) {
    tick();
    sm().current = "jump";
    tick();
    EXPECT_EQ(clip(), "jump");
    EXPECT_FLOAT_EQ(sm().state_time, 0.0F);
}

// #515: entering a state whose clip is already playing starts the clip over
// (it used to stay where it was, clamped at the end of a non-looping clip).
TEST_F(AnimStateMachine, ASelfTransitionRestartsItsClip) {
    json m = machine();
    m["transitions"].push_back({{"from", "jump"}, {"to", "jump"},
                                {"when", {{{"parameter", "again"}, {"op", "=="}, {"value", 1}}}}});
    m["parameters"] = {{"again", 0.0}, {"jump", 0.0}, {"speed", 0.0}};
    ASSERT_OK(s::apply_component(reg, e, "anim_state_machine", m, true));
    tick();
    s::jump_to_state(sm(), "jump");
    tick();
    ASSERT_EQ(sm().current, "jump");
    animator().time = 0.95F; // near the end of the 1 s clip
    tick(3);
    ASSERT_GT(sm().state_time, 0.0F);
    ASSERT_TRUE(s::set_parameter(sm(), "again", 1.0F));
    tick();
    EXPECT_EQ(sm().current, "jump");
    EXPECT_FLOAT_EQ(animator().time, 0.0F) << "the clip plays again from its start";
    EXPECT_FLOAT_EQ(sm().state_time, 0.0F);
}

// ... but a transition between two different states that share a clip keeps
// the clip where it is (walk and jog are one clip at two speeds).
TEST_F(AnimStateMachine, StatesSharingAClipCarryItOn) {
    json m = machine();
    m["states"] = {{{"name", "walk"}, {"clip", "walk"}, {"speed", 1.0}},
                   {{"name", "jog"}, {"clip", "walk"}, {"speed", 2.0}}};
    m["transitions"] = {{{"from", "walk"}, {"to", "jog"},
                         {"when", {{{"parameter", "speed"}, {"op", ">"}, {"value", 0.5}}}}}};
    m["initial"] = "walk";
    ASSERT_OK(s::apply_component(reg, e, "anim_state_machine", m, true));
    tick();
    ASSERT_EQ(sm().current, "walk");
    animator().time = 0.6F; // the walk cycle is part way through
    ASSERT_TRUE(s::set_parameter(sm(), "speed", 1.0F));
    tick();
    ASSERT_EQ(sm().current, "jog");
    EXPECT_FLOAT_EQ(animator().speed, 2.0F) << "the new state's speed";
    EXPECT_FLOAT_EQ(animator().time, 0.6F) << "the shared clip carries on";
    EXPECT_FLOAT_EQ(sm().state_time, 0.0F) << "the machine's time in state restarts";
}

TEST_F(AnimStateMachine, JumpingToTheCurrentStateRestartsIt) {
    tick();
    animator().time = 0.7F;
    tick(2);
    ASSERT_GT(sm().state_time, 0.0F);
    s::jump_to_state(sm(), "idle"); // the state already playing
    tick();
    EXPECT_FLOAT_EQ(animator().time, 0.0F);
    EXPECT_FLOAT_EQ(sm().state_time, 0.0F);
    EXPECT_FALSE(sm().reenter) << "one request, one restart";
    tick();
    EXPECT_GT(sm().state_time, 0.0F) << "and it carries on afterwards";
}

// #515: an edit to the running state (the inspector) reaches the Animator on
// the next update, keeping the state's time; other states wait until entered.
TEST_F(AnimStateMachine, EditsToTheRunningStateApplyAtOnce) {
    tick(3);
    const float time_in_state = sm().state_time;
    sm().states[0].speed = 3.0F; // idle, the running state
    sm().states[1].speed = 4.0F; // walk
    s::state_edited(sm(), "walk");
    tick();
    EXPECT_FLOAT_EQ(animator().speed, 1.0F) << "walk is not running";
    s::state_edited(sm(), "idle");
    tick();
    EXPECT_FLOAT_EQ(animator().speed, 3.0F);
    EXPECT_NEAR(sm().state_time, time_in_state + 2 * k_dt, 1e-5F) << "the state kept counting";
}

// A saved (or snapshotted) playing machine resumes where it was on load:
// the decoded `current` is not a jump, so state_time keeps counting.
TEST_F(AnimStateMachine, ARestoredMachineResumesMidState) {
    tick();
    ASSERT_TRUE(s::set_parameter(sm(), "jump", 1.0F));
    tick();
    ASSERT_TRUE(s::set_parameter(sm(), "jump", 0.0F));
    tick(8); // 0.8 s into the 1 s jump
    const json saved = s::encode_components(reg, e)["anim_state_machine"];
    ASSERT_EQ(saved["current"], "jump");

    const entt::entity loaded = reg.create();
    s::Animator& a = reg.emplace<s::Animator>(loaded, animator());
    a.clip = a.clips[0]; // a freshly loaded model plays its first clip
    ASSERT_OK(s::apply_component(reg, loaded, "anim_state_machine", saved, true));
    s::anim_state_machine_system(reg, k_dt);
    const auto& restored = reg.get<s::AnimStateMachineComponent>(loaded);
    EXPECT_EQ(restored.current, "jump");
    EXPECT_NEAR(restored.state_time, 0.9F, 1e-4F) << "kept counting, not restarted";
    EXPECT_EQ(s::animator_clip_name(a, 2), "jump");
    EXPECT_EQ(a.clip.id(), a.clips[2].id()) << "the animator is back on the state's clip";
    s::anim_state_machine_system(reg, k_dt);
    s::anim_state_machine_system(reg, k_dt);
    EXPECT_EQ(restored.current, "idle") << "the exit_time transition fires on time";
}

TEST_F(AnimStateMachine, TheCodecRoundTripsTheMachine) {
    tick();
    const json encoded = s::encode_components(reg, e)["anim_state_machine"];
    EXPECT_EQ(encoded["states"].size(), 3U);
    EXPECT_EQ(encoded["transitions"][2]["from"], "*");
    EXPECT_EQ(encoded["transitions"][0]["when"][0]["op"], ">");
    EXPECT_EQ(encoded["transitions"][3]["exit_time"], 1.0);
    EXPECT_FALSE(encoded["transitions"][0].contains("exit_time"));
    EXPECT_EQ(encoded["parameters"], (json{{"jump", 0.0}, {"speed", 0.0}}));
    EXPECT_EQ(encoded["current"], "idle");

    const entt::entity copy = reg.create();
    reg.emplace<s::Animator>(copy, animator());
    ASSERT_OK(s::apply_component(reg, copy, "anim_state_machine", encoded, true));
    EXPECT_EQ(s::encode_components(reg, copy)["anim_state_machine"], encoded);
}

TEST_F(AnimStateMachine, InconsistentMachinesAreRefusedAndChangeNothing) {
    const auto refused = [&](const json& patch, const std::string& part) {
        auto r = s::apply_component(reg, e, "anim_state_machine", patch, true);
        ASSERT_FALSE(r.has_value()) << patch.dump();
        EXPECT_NE(r.error().message.find(part), std::string::npos) << r.error().message;
    };
    refused({{"initial", "fly"}}, "initial: no state 'fly'");
    refused({{"transitions", {{{"from", "idle"}, {"to", "fly"}}}}}, "transitions[0].to: no state 'fly'");
    refused({{"transitions", {{{"to", "walk"}, {"when", {{{"parameter", "height"}}}}}}}},
            "no parameter 'height'");
    refused({{"transitions", {{{"to", "walk"}, {"when", {{{"parameter", "speed"}, {"op", "~"}}}}}}}}, "op");
    refused({{"states", {{{"name", "a"}, {"clip", "idle"}}, {{"name", "a"}, {"clip", "walk"}}}}},
            "duplicate state name 'a'");
    refused({{"states", {{{"name", "a"}, {"clip", "swim"}}}}, {"transitions", json::array()}, {"initial", ""}},
            "no clip 'swim' (available: idle, walk, jump)");
    refused({{"parameters", {{"speed", "fast"}}}}, "parameters.speed");
    refused({{"states", {{{"name", "*"}, {"clip", "idle"}}}}, {"transitions", json::array()}, {"initial", ""}},
            "means any state");
    EXPECT_EQ(sm().states.size(), 3U) << "a refused edit leaves the machine as it was";

    // Files load leniently: a clip still loading is not an error there.
    const entt::entity other = reg.create();
    reg.emplace<s::Animator>(other);
    EXPECT_OK(s::apply_component(reg, other, "anim_state_machine",
                                 {{"states", {{{"name", "a"}, {"clip", "later"}}}}}, false));
}

TEST_F(AnimStateMachine, RemoteEditsNeedAnAnimator) {
    const entt::entity bare = reg.create();
    auto r = s::apply_component(reg, bare, "anim_state_machine", machine(), true);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("no animator"), std::string::npos);
}

TEST(AudioMix, JsonMergesBusesAndRefusesUnknownOnes) {
    s::AudioMix mix;
    EXPECT_FLOAT_EQ(mix.gain(engine::audio::AudioBus::music), 1.0F);
    ASSERT_OK(s::apply_audio_mix_json(mix, {{"music", {{"volume", 0.5}}}, {"sfx", {{"muted", true}}}}, true));
    EXPECT_FLOAT_EQ(mix.gain(engine::audio::AudioBus::music), 0.5F);
    EXPECT_FLOAT_EQ(mix.gain(engine::audio::AudioBus::sfx), 0.0F);
    EXPECT_FLOAT_EQ(mix[engine::audio::AudioBus::sfx].volume, 1.0F) << "mute keeps the volume";
    const json encoded = s::encode_audio_mix(mix);
    EXPECT_EQ(encoded["music"]["volume"], 0.5);
    EXPECT_EQ(encoded["sfx"]["muted"], true);
    EXPECT_EQ(encoded.size(), engine::audio::bus_count);

    const s::AudioMix before = mix;
    auto bad = s::apply_audio_mix_json(mix, {{"music", {{"volume", 0.1}}}, {"voice", {{"volume", 1}}}}, true);
    ASSERT_FALSE(bad.has_value());
    EXPECT_NE(bad.error().message.find("voice"), std::string::npos);
    EXPECT_FALSE(s::apply_audio_mix_json(mix, {{"music", {{"volume", 9}}}}, true).has_value());
    EXPECT_FALSE(s::apply_audio_mix_json(mix, {{"music", {{"loud", true}}}}, true).has_value());
    EXPECT_FLOAT_EQ(mix[engine::audio::AudioBus::music].volume, before[engine::audio::AudioBus::music].volume)
        << "a refused edit changes nothing";
    EXPECT_OK(s::apply_audio_mix_json(mix, {{"voice", {{"volume", 1}}}, {"version", 1}}, false))
        << "files decode leniently";
}

TEST(AudioMix, PlayChangesRevertWithTheSnapshot) {
    s::Scene scene;
    s::audio_mix_mut(scene.registry())[engine::audio::AudioBus::music].volume = 0.25F;
    const s::SceneSnapshot snap = s::capture_scene(scene);
    s::audio_mix_mut(scene.registry())[engine::audio::AudioBus::music].muted = true;
    s::restore_scene(scene, snap);
    const s::AudioMix mix = s::audio_mix(scene.registry());
    EXPECT_FLOAT_EQ(mix[engine::audio::AudioBus::music].volume, 0.25F);
    EXPECT_FALSE(mix[engine::audio::AudioBus::music].muted);
}

} // namespace
