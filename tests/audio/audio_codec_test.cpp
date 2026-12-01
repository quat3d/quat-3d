// JSON codec entries for the audio components (scene files + remote API).

#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "support/expect_ok.hpp"

namespace {

using json = nlohmann::json;
namespace s = engine::scene;
namespace a = engine::audio;

class AudioCodec : public ::testing::Test {
protected:
    entt::registry r;
    entt::entity   e = r.create();

    [[nodiscard]] auto apply(std::string_view name, const json& v, bool strict = true) {
        return s::apply_component(r, e, name, v, strict);
    }
};

TEST_F(AudioCodec, RoundTripsSourceAndListener) {
    const json authored = {
        {"audio_source", {{"clip", "assets/audio/wind.flac"}, {"bus", "ambience"}, {"volume", 0.75},
                          {"pitch", 1.25}, {"loop", true}, {"play_on_start", false},
                          {"spatial", true}, {"min_distance", 2}, {"max_distance", 40},
                          {"rolloff", 0.5}, {"doppler", 1}}},
        {"audio_listener", {{"active", false}}},
    };
    for (const auto& [name, value] : authored.items()) ASSERT_OK(apply(name, value)) << name;

    const auto& src = r.get<s::AudioSource>(e);
    EXPECT_EQ(src.clip, "assets/audio/wind.flac");
    EXPECT_EQ(src.bus, a::AudioBus::ambience);
    EXPECT_FLOAT_EQ(src.pitch, 1.25F);
    EXPECT_FALSE(src.play_on_start);
    EXPECT_FALSE(r.get<s::AudioListener>(e).active);

    const json first = s::encode_components(r, e);
    json authored_fields = first["audio_source"];
    authored_fields.erase("state"); // read-only playback state (issue #280)
    EXPECT_EQ(authored_fields, authored["audio_source"]);
    const entt::entity copy = r.create();
    for (const auto& [name, value] : first.items()) {
        ASSERT_OK(s::apply_component(r, copy, name, value, true)) << name;
    }
    EXPECT_EQ(s::encode_components(r, copy), first);
}

TEST_F(AudioCodec, CommandIsWriteOnlyAndMergesKeepOtherFields) {
    ASSERT_OK(apply("audio_source", {{"clip", "a.wav"}, {"volume", 0.3}}));
    ASSERT_OK(apply("audio_source", {{"command", "play"}}));
    const auto& src = r.get<s::AudioSource>(e);
    EXPECT_EQ(src.command, s::AudioCommand::play);
    EXPECT_EQ(src.clip, "a.wav");
    EXPECT_FLOAT_EQ(src.volume, 0.3F);
    EXPECT_FALSE(s::encode_components(r, e)["audio_source"].contains("command"));
}

// Issue #280: scene.get reports playback so a remote play can be verified;
// scene files leave it out, and writing it back is ignored.
TEST_F(AudioCodec, PlaybackStateIsReadOnly) {
    ASSERT_OK(apply("audio_source", {{"clip", "a.wav"}}));
    auto& src = r.get<s::AudioSource>(e);
    EXPECT_EQ(s::encode_components(r, e)["audio_source"]["state"],
              json({{"playing", false}, {"paused", false}, {"position_s", 0.0}}));
    src.state = a::Playback::paused;
    src.position_s = 1.5F;
    EXPECT_EQ(s::encode_components(r, e)["audio_source"]["state"],
              json({{"playing", false}, {"paused", true}, {"position_s", 1.5}}));
    EXPECT_FALSE(s::encode_components(r, e, {.include_read_only = false})["audio_source"].contains("state"))
        << "scene files hold authored data only";

    ASSERT_OK(apply("audio_source", {{"state", {{"playing", true}, {"position_s", 9}}}, {"volume", 0.5}}));
    EXPECT_EQ(src.state, a::Playback::paused) << "state cannot be written";
    EXPECT_FLOAT_EQ(src.position_s, 1.5F);
    EXPECT_FLOAT_EQ(src.volume, 0.5F);
}

TEST_F(AudioCodec, RejectsMalformedValues) {
    const json cases[] = {
        {{"clip", 5}},
        {{"clip", std::string("a\0b.wav", 7)}},
        {{"clip", std::string(5000, 'x')}},
        {{"clip", "/etc/hosts"}},     // issue #66: clips are project-relative
        {{"clip", "../outside.wav"}},
        {{"clip", "audio/../../outside.wav"}},
        {{"bus", "loud"}},
        {{"volume", -1}},
        {{"volume", "max"}},
        {{"pitch", 0}},
        {{"min_distance", 0}},
        {{"min_distance", 10}, {"max_distance", 5}},
        {{"rolloff", -1}},
        {{"doppler", 100}},
        {{"loop", 1}},
        {{"command", "rewind"}},
        {{"colume", 1}},
        json::array({1, 2}),
    };
    for (const json& c : cases) {
        EXPECT_FALSE(apply("audio_source", c)) << "accepted " << c.dump();
    }
    EXPECT_FALSE(apply("audio_listener", {{"active", "yes"}}));
    EXPECT_FALSE(r.all_of<s::AudioSource>(e)) << "a rejected decode must not add the component";
    // Scene files decode leniently: unknown fields are skipped.
    EXPECT_OK(apply("audio_source", {{"colume", 1}}, /*strict=*/false));
}

TEST_F(AudioCodec, RemovesComponents) {
    ASSERT_OK(apply("audio_source", json::object()));
    ASSERT_OK(apply("audio_listener", json::object()));
    EXPECT_TRUE(s::remove_component(r, e, "audio_source"));
    EXPECT_TRUE(s::remove_component(r, e, "audio_listener"));
    EXPECT_FALSE((r.any_of<s::AudioSource, s::AudioListener>(e)));
    const auto* info = s::find_component_info("audio_source");
    ASSERT_NE(info, nullptr);
    EXPECT_TRUE(info->addable);
}

} // namespace
