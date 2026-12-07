#include "audio_inspector.hpp"

#include <array>
#include <span>

#include <entt/entity/registry.hpp>
#include <imgui.h>

#include "engine/audio/audio_types.hpp"
#include "engine/scene/components.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

[[nodiscard]] const char* state_label(const scene::AudioSource& s) {
    if (s.sound == audio::invalid_sound) {
        // resolved is set once a load was attempted for the current clip.
        return s.resolved != 0 && !s.clip.empty() ? "load failed (see log)" : "not loaded";
    }
    switch (s.state) {
    case audio::Playback::playing:
        return "playing";
    case audio::Playback::paused:
        return "paused";
    case audio::Playback::stopped:
        break;
    }
    return "stopped";
}

void audio_source_rows(scene::AudioSource& source, const std::filesystem::path& project_root) {
    const scene::AudioSource d{};
    // Commit the path on Enter / focus loss only: every keystroke would
    // otherwise reload (and fail to load) a half-typed file name.
    static constexpr std::array<std::string_view, 4> exts = {".wav", ".flac", ".mp3", ".ogg"};
    const ui::AssetSpec spec{.root = project_root, .extensions = exts};
    (void)ui::prop_asset("Clip", source.clip, spec,
                         {.reset = d.clip,
                          .tooltip = "wav / flac / mp3, relative to the project root (or absolute). "
                                     "Music and ambience stream from disk; sfx and ui decode to memory. "
                                     "Red: the file is missing (Relink picks another)."});
    static constexpr std::array<ui::EnumItem, audio::bus_count> buses = {{
        {static_cast<int>(audio::AudioBus::master), "master", nullptr},
        {static_cast<int>(audio::AudioBus::music), "music", "Streams from disk"},
        {static_cast<int>(audio::AudioBus::sfx), "sfx", "Decoded to memory"},
        {static_cast<int>(audio::AudioBus::ui), "ui", "Decoded to memory"},
        {static_cast<int>(audio::AudioBus::ambience), "ambience", "Streams from disk"},
    }};
    (void)ui::prop_enum("Bus", source.bus, std::span<const ui::EnumItem>(buses), {.reset = d.bus});
    (void)ui::prop_float("Volume", source.volume,
                         {.speed = 0.01F, .min = 0.0F, .max = 2.0F, .format = "%.2f", .slider = true,
                          .clamp = true},
                         {.reset = d.volume});
    (void)ui::prop_float("Pitch", source.pitch,
                         {.speed = 0.01F, .min = 0.25F, .max = 4.0F, .format = "%.2f", .slider = true,
                          .clamp = true},
                         {.reset = d.pitch, .tooltip = "Playback speed multiplier (1 = as recorded)"});
    (void)ui::prop_bool("Loop", source.loop, {.reset = d.loop});
    (void)ui::prop_bool("Play on start", source.play_on_start, {.reset = d.play_on_start});
    (void)ui::prop_bool("3D (spatial)", source.spatial,
                        {.reset = d.spatial,
                         .tooltip = "Attenuated and panned by its distance to the listener"});
    if (source.spatial) {
        (void)ui::prop_float("Min distance", source.min_distance,
                             {.speed = 0.05F, .min = 0.01F, .max = 1000.0F, .format = "%.2f m"},
                             {.reset = d.min_distance, .tooltip = "Full volume inside this distance"});
        (void)ui::prop_float("Max distance", source.max_distance,
                             {.speed = 0.5F, .min = 0.01F, .max = 100000.0F, .format = "%.1f m"},
                             {.reset = d.max_distance, .tooltip = "Silent beyond this distance"});
        if (source.max_distance < source.min_distance) source.max_distance = source.min_distance;
        (void)ui::prop_float("Rolloff", source.rolloff,
                             {.speed = 0.01F, .min = 0.0F, .max = 10.0F, .format = "%.2f", .slider = true,
                              .clamp = true},
                             {.reset = d.rolloff});
        (void)ui::prop_float("Doppler", source.doppler,
                             {.speed = 0.01F, .min = 0.0F, .max = 2.0F, .format = "%.2f", .slider = true,
                              .clamp = true},
                             {.reset = d.doppler});
    }
    ui::prop_value("State", state_label(source));
}

} // namespace

void draw_audio_source(scene::AudioSource& source, const std::filesystem::path& project_root) {
    if (ui::begin_property_grid("audio-source")) {
        audio_source_rows(source, project_root);
        ui::end_property_grid();
    }
    // The preview transport: sets the command the audio system consumes.
    const float w = (ImGui::GetContentRegionAvail().x - 2.0F * ImGui::GetStyle().ItemSpacing.x) / 3.0F;
    const ImVec2 size(w, 0.0F);
    if (ui::button("Play", ui::ButtonKind::primary, size)) source.command = scene::AudioCommand::play;
    ImGui::SameLine();
    const bool paused = source.state == audio::Playback::paused;
    if (ui::button(paused ? "Resume" : "Pause", ui::ButtonKind::secondary, size)) {
        source.command = paused ? scene::AudioCommand::resume : scene::AudioCommand::pause;
    }
    ImGui::SameLine();
    if (ui::button("Stop", ui::ButtonKind::secondary, size)) source.command = scene::AudioCommand::stop;
}

void draw_audio_listener(entt::registry& registry, entt::entity entity,
                         scene::AudioListener& listener) {
    if (ui::begin_property_grid("audio-listener")) {
        // Radio semantics: activating this one deactivates the others.
        if (ui::prop_bool("Active", listener.active,
                          {.reset = true,
                           .tooltip = "The listener (the player's ears) follows this entity"}) &&
            listener.active) {
            for (auto [other, l] : registry.view<scene::AudioListener>().each()) {
                if (other != entity) l.active = false;
            }
        }
        ui::prop_note("Without an active listener, the audio listens from the camera.");
        ui::end_property_grid();
    }
}

} // namespace engine::editor
