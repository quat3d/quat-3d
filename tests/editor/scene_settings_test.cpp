// The Scene panel's audio mix editing (issue #560, src/editor/scene_settings.hpp):
// the edit path the volume sliders and mute toggles call. It writes through
// scene::audio_mix_mut() like audio.set_mix, so Stop reverts it, and the scene
// file carries a mix only while it differs from the default.

#ifdef ENGINE_EDITOR

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "editor/scene_settings.hpp"
#include "editor/shell/panels.hpp"
#include "editor/shell/prefs.hpp"
#include "engine/scene/audio_mix.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_io.hpp"
#include "engine/scene/scene_snapshot.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace ed = engine::editor;
namespace s = engine::scene;
namespace sh = engine::editor::shell;
using engine::audio::AudioBus;

TEST(SceneSettingsAudio, AnEditChangesTheMixAndANoOpDoesNot) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    // The panel shows the defaults: drawing and re-submitting them is no edit,
    // and does not make the scene carry a mix.
    EXPECT_FALSE(ed::edit_scene_audio_bus(r, AudioBus::music, 1.0F, false));
    EXPECT_EQ(r.ctx().find<s::AudioMix>(), nullptr);

    EXPECT_TRUE(ed::edit_scene_audio_bus(r, AudioBus::music, 0.5F, false));
    EXPECT_FLOAT_EQ(s::audio_mix(r)[AudioBus::music].volume, 0.5F);
    EXPECT_FALSE(s::audio_mix(r)[AudioBus::music].muted);
    EXPECT_FALSE(ed::edit_scene_audio_bus(r, AudioBus::music, 0.5F, false)) << "the same values";

    EXPECT_TRUE(ed::edit_scene_audio_bus(r, AudioBus::sfx, 1.0F, true));
    EXPECT_TRUE(s::audio_mix(r)[AudioBus::sfx].muted);
    EXPECT_FLOAT_EQ(s::audio_mix(r)[AudioBus::sfx].volume, 1.0F) << "a mute keeps the volume";
    EXPECT_FLOAT_EQ(s::audio_mix(r).gain(AudioBus::sfx), 0.0F);
    EXPECT_FLOAT_EQ(s::audio_mix(r)[AudioBus::master].volume, 1.0F) << "other buses are untouched";
}

TEST(SceneSettingsAudio, VolumesStayInsideTheRangeTheRemoteHandlerAccepts) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    EXPECT_TRUE(ed::edit_scene_audio_bus(r, AudioBus::master, 9.0F, false));
    EXPECT_FLOAT_EQ(s::audio_mix(r)[AudioBus::master].volume, s::k_max_bus_volume);
    EXPECT_TRUE(ed::edit_scene_audio_bus(r, AudioBus::master, -2.0F, false));
    EXPECT_FLOAT_EQ(s::audio_mix(r)[AudioBus::master].volume, 0.0F);
    EXPECT_TRUE(ed::edit_scene_audio_bus(r, AudioBus::master, std::numeric_limits<float>::quiet_NaN(), false));
    EXPECT_FLOAT_EQ(s::audio_mix(r)[AudioBus::master].volume, 1.0F) << "a NaN counts as unity";
    // What the panel writes is what audio.set_mix would accept back.
    ASSERT_TRUE(ed::edit_scene_audio_bus(r, AudioBus::ui, s::k_max_bus_volume, true));
    s::AudioMix other;
    ASSERT_OK(s::apply_audio_mix_json(other, s::encode_audio_mix(s::audio_mix(r)), /*strict=*/true));
    EXPECT_EQ(other, s::audio_mix(r));
}

// audio.set_mix covers the mute the panel's toggle writes, and both end in
// the same state.
TEST(SceneSettingsAudio, RemoteSetMixReachesTheSameStateAsThePanel) {
    s::Scene by_panel;
    s::Scene by_remote;
    ASSERT_TRUE(ed::edit_scene_audio_bus(by_panel.registry(), AudioBus::ambience, 0.25F, true));
    ASSERT_OK(s::apply_audio_mix_json(s::audio_mix_mut(by_remote.registry()),
                                      {{"ambience", {{"volume", 0.25}, {"muted", true}}}}, /*strict=*/true));
    EXPECT_EQ(s::audio_mix(by_panel.registry()), s::audio_mix(by_remote.registry()));
}

TEST(SceneSettingsAudio, StopRevertsEditsMadeDuringPlay) {
    s::Scene scene;
    ASSERT_TRUE(ed::edit_scene_audio_bus(scene.registry(), AudioBus::music, 0.25F, false));
    const s::SceneSnapshot before_play = s::capture_scene(scene);
    ASSERT_TRUE(ed::edit_scene_audio_bus(scene.registry(), AudioBus::music, 2.0F, true));
    ASSERT_TRUE(ed::edit_scene_audio_bus(scene.registry(), AudioBus::ui, 0.0F, false));
    s::restore_scene(scene, before_play);
    const s::AudioMix mix = s::audio_mix(scene.registry());
    EXPECT_FLOAT_EQ(mix[AudioBus::music].volume, 0.25F);
    EXPECT_FALSE(mix[AudioBus::music].muted);
    EXPECT_FLOAT_EQ(mix[AudioBus::ui].volume, 1.0F);
}

TEST(SceneSettingsAudio, TheSceneFileCarriesAMixOnlyWhileItDiffersFromTheDefault) {
    s::Scene scene;
    (void)scene.create_entity("thing");
    const auto path = std::filesystem::temp_directory_path() / "quat_scene_settings_audio.json";
    const auto saved_has_mix = [&] {
        EXPECT_TRUE(s::save_scene(scene, path).has_value());
        std::ifstream in(path);
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        return text.find("audio_mix") != std::string::npos;
    };
    EXPECT_FALSE(saved_has_mix());
    ASSERT_TRUE(ed::edit_scene_audio_bus(scene.registry(), AudioBus::music, 0.5F, false));
    EXPECT_TRUE(saved_has_mix());
    // Back to the defaults through the panel: no block again (the mix object
    // exists, but equals the default).
    ASSERT_TRUE(ed::edit_scene_audio_bus(scene.registry(), AudioBus::music, 1.0F, false));
    EXPECT_FALSE(saved_has_mix());
    std::filesystem::remove(path);
}

TEST(SceneSettingsPanel, IsAClosablePanelClosedUntilWanted) {
    const auto panel = sh::find_panel("scene");
    ASSERT_TRUE(panel.has_value());
    EXPECT_EQ(*panel, sh::Panel::scene_settings);
    EXPECT_TRUE(sh::panel_info(*panel).closable);
    // Closed by default: no tab is added to the default layout until the
    // user opens it (View > Scene, or the command palette).
    EXPECT_FALSE(sh::default_prefs().panel_open[static_cast<std::size_t>(*panel)]);
}

} // namespace

#endif // ENGINE_EDITOR
