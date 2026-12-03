// animation.params / animation.set_params and audio.mix / audio.set_mix
// (ROADMAP A14.3, #336) through RpcServer::call: reply shapes, validation
// that changes nothing on error, and machine authoring through scene.update.

#include <string>

#include <gtest/gtest.h>

#include "animation/test_rig.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/scene/anim_state_machine.hpp"
#include "engine/scene/audio_mix.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace anim = engine::animation;

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

class WorldAnimAudio : public quat::test::WorldCommands {
protected:
    engine::asset::AssetManager assets;
    entt::entity                hero = entt::null;

    void SetUp() override {
        register_commands();
        hero = scene.create_entity("hero");
        auto& a = reg().emplace<engine::scene::Animator>(hero);
        for (const char* name : {"idle", "run"}) {
            a.clips.push_back(assets.load<anim::AnimClipAsset>(name, [n = std::string(name)](const auto&) {
                anim::AnimClipAsset c = quat::test::child_translation_clip({0.0F, 0.0F, 0.0F});
                c.name = n;
                return c;
            }));
        }
        a.clip = a.clips[0];
    }

    void author() {
        ok("scene.update",
           {{"entity", "hero"},
            {"components",
             {{"anim_state_machine",
               {{"states", {{{"name", "idle"}, {"clip", "idle"}}, {{"name", "run"}, {"clip", "run"}}}},
                {"transitions",
                 {{{"from", "idle"}, {"to", "run"}, {"when", {{{"parameter", "speed"}, {"op", ">"}, {"value", 1}}}}}}},
                {"parameters", {{"speed", 0}, {"armed", 0}}}}}}}});
    }
};

TEST_F(WorldAnimAudio, MachinesAreAuthoredWithSceneUpdateAndDrivenByParams) {
    author();
    Json r = ok("animation.params", {{"entity", "hero"}});
    EXPECT_TRUE(r["current"].is_null()) << "starts in play";
    EXPECT_EQ(r["states"], (Json{"idle", "run"}));
    EXPECT_EQ(r["clip"], "idle");

    r = ok("animation.set_params", {{"entity", "hero"}, {"parameters", {{"speed", 3}, {"armed", true}}}});
    EXPECT_EQ(r["parameters"]["speed"], 3.0);
    EXPECT_EQ(r["parameters"]["armed"], 1.0);
    engine::scene::anim_state_machine_system(reg(), 0.1F); // enters idle
    engine::scene::anim_state_machine_system(reg(), 0.1F); // speed > 1: run
    r = ok("animation.params", {{"entity", "hero"}});
    EXPECT_EQ(r["current"], "run");
    EXPECT_EQ(r["clip"], "run");

    r = ok("animation.set_params", {{"entity", "hero"}, {"state", "idle"}});
    EXPECT_EQ(r["current"], "idle");
}

TEST_F(WorldAnimAudio, ParamErrorsArePreciseAndChangeNothing) {
    EXPECT_TRUE(has(err("animation.params", {{"entity", "hero"}}, code::invalid_params), "no anim_state_machine"));
    author();
    EXPECT_TRUE(has(err("animation.set_params", {{"entity", "hero"}}, code::invalid_params), "parameters"));
    EXPECT_TRUE(has(err("animation.set_params", {{"entity", "hero"}, {"parameters", {{"speed", 2}, {"height", 1}}}},
                        code::invalid_params),
                    "height: not declared (declared: armed, speed)"));
    EXPECT_EQ(ok("animation.params", {{"entity", "hero"}})["parameters"]["speed"], 0.0)
        << "a refused request sets nothing";
    EXPECT_TRUE(has(err("animation.set_params", {{"entity", "hero"}, {"parameters", {{"speed", "fast"}}}},
                        code::invalid_params),
                    "speed"));
    EXPECT_TRUE(has(err("animation.set_params", {{"entity", "hero"}, {"state", "fly"}}, code::invalid_params),
                    "no state 'fly' (states: idle, run)"));
    EXPECT_TRUE(has(err("scene.update",
                        {{"entity", "hero"},
                         {"components", {{"anim_state_machine", {{"states", {{{"name", "x"}, {"clip", "swim"}}}},
                                                                 {"transitions", Json::array()}}}}}},
                        code::invalid_params),
                    "no clip 'swim'"));
}

TEST_F(WorldAnimAudio, TheMixIsReadAndSetPerBus) {
    Json r = ok("audio.mix");
    EXPECT_EQ(r["buses"]["music"]["volume"], 1.0);
    r = ok("audio.set_mix", {{"buses", {{"music", {{"volume", 0.5}}}, {"ui", {{"muted", true}}}}}});
    EXPECT_EQ(r["buses"]["music"]["volume"], 0.5);
    EXPECT_EQ(r["buses"]["ui"]["muted"], true);
    EXPECT_FLOAT_EQ(engine::scene::audio_mix(reg()).gain(engine::audio::AudioBus::ui), 0.0F);

    EXPECT_TRUE(has(err("audio.set_mix", Json::object(), code::invalid_params), "buses"));
    EXPECT_TRUE(has(err("audio.set_mix", {{"buses", {{"voice", {{"volume", 1}}}}}}, code::invalid_params), "voice"));
    EXPECT_TRUE(has(err("audio.set_mix", {{"buses", {{"music", {{"volume", 5}}}}}}, code::invalid_params), "volume"));
    EXPECT_EQ(ok("audio.mix")["buses"]["music"]["volume"], 0.5);
}

} // namespace
