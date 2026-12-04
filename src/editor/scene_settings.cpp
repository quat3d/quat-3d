#include "scene_settings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include <entt/entity/registry.hpp>
#include <imgui.h>

#include "engine/scene/audio_mix.hpp"
#include "engine/scene/scene.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

bool edit_scene_audio_bus(entt::registry& registry, audio::AudioBus bus, float volume, bool muted) {
    if (!std::isfinite(volume)) volume = 1.0F;
    volume = std::clamp(volume, 0.0F, scene::k_max_bus_volume);
    const scene::AudioBusMix now = scene::audio_mix(registry)[bus];
    if (now.volume == volume && now.muted == muted) return false;
    scene::AudioBusMix& target = scene::audio_mix_mut(registry)[bus];
    target.volume = volume;
    target.muted = muted;
    return true;
}

namespace {

constexpr std::array<const char*, audio::bus_count> k_titles = {"Master", "Music", "SFX", "UI", "Ambience"};

void draw_audio_mix(entt::registry& registry) {
    if (!ui::section_header("Audio mix")) return;
    if (!ui::begin_property_grid("audio_mix")) return;
    const scene::AudioMix mix = scene::audio_mix(registry);
    for (std::size_t i = 0; i < audio::bus_count; ++i) {
        const auto bus = static_cast<audio::AudioBus>(i);
        float volume = mix[bus].volume;
        bool muted = mix[bus].muted;
        const std::string volume_label = std::string(k_titles[i]) + " volume";
        const std::string mute_label = std::string(k_titles[i]) + " mute";
        bool edited = ui::prop_float(volume_label.c_str(), volume,
                                     {.speed = 0.01F, .min = 0.0F, .max = scene::k_max_bus_volume,
                                      .format = "%.2f", .slider = true, .clamp = true},
                                     {.reset = 1.0F,
                                      .tooltip = "Linear gain applied to the whole bus (1 = unity, 4 = +12 dB)"});
        edited |= ui::prop_bool(mute_label.c_str(), muted,
                                {.reset = false, .tooltip = "Silences the bus without losing its volume"});
        if (edited) (void)edit_scene_audio_bus(registry, bus, volume, muted);
    }
    ui::end_property_grid();
}

} // namespace

void draw_scene_settings(scene::Scene& scene, const char* window_name, bool* open) {
    if (open != nullptr && !*open) return;
    if (!ImGui::Begin(window_name, open)) {
        ImGui::End();
        return;
    }
    draw_audio_mix(scene.registry());
    ImGui::End();
}

} // namespace engine::editor
