#pragma once

// The Scene panel (issue #560): the scene-level settings that are not
// components. Today the audio bus mix (audio_mix.hpp, A14.3): a volume
// (0..4, linear) and a mute per bus. Private editor header.
//
// Edits go through scene::audio_mix_mut(), the function audio.set_mix and
// the scene file's "audio_mix" block use, so they travel with Play/Stop's
// snapshot (Stop reverts them), reach the AudioEngine through audio_system
// and are written to the scene file only while the mix differs from the
// default (scene_io.cpp).

#include <entt/entity/fwd.hpp>

#include "engine/audio/audio_types.hpp"

namespace engine::scene {
class Scene;
}

namespace engine::editor {

// The edit path of the panel's widgets, apart from ImGui: sets `bus` of the
// registry's mix to `volume` (clamped into 0..k_max_bus_volume; a non-finite
// value counts as 1) and `muted`. Returns whether the mix changed. The
// registry's mix is only created (audio_mix_mut) when something differs, so
// drawing the panel never makes an untouched scene carry a mix.
bool edit_scene_audio_bus(entt::registry& registry, audio::AudioBus bus, float volume, bool muted);

// The "Scene" window. Does nothing while `*open` is false.
void draw_scene_settings(scene::Scene& scene, const char* window_name, bool* open);

} // namespace engine::editor
