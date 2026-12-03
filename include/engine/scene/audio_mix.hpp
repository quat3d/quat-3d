#pragma once

// Scene-level audio mix (ROADMAP A14.3, issue #336): a volume and a mute per
// bus (master, music, sfx, ui, ambience; audio_types.hpp). Like the physics
// settings it is scene data, not per-entity: it lives in the registry's
// context, travels with the scene (scene files' optional, versioned
// "audio_mix" block, the editor's play snapshot) and audio_system pushes it
// into the AudioEngine every frame, so scene JSON, Lua (`audio.set_bus`) and
// remote control (`audio.mix`) all edit the same values.

#include <array>
#include <expected>

#include <entt/entity/fwd.hpp>
#include <nlohmann/json_fwd.hpp>

#include "engine/audio/audio_types.hpp"
#include "engine/core/error.hpp"

namespace engine::scene {

struct AudioBusMix {
    float volume = 1.0F; // linear gain, 1 = unity
    bool  muted = false;

    [[nodiscard]] bool operator==(const AudioBusMix&) const = default;
};

struct AudioMix {
    std::array<AudioBusMix, audio::bus_count> buses{};

    [[nodiscard]] bool operator==(const AudioMix&) const = default;

    [[nodiscard]] AudioBusMix& operator[](audio::AudioBus bus) { return buses[static_cast<std::size_t>(bus)]; }
    [[nodiscard]] const AudioBusMix& operator[](audio::AudioBus bus) const {
        return buses[static_cast<std::size_t>(bus)];
    }
    // The gain the engine applies: 0 while muted.
    [[nodiscard]] float gain(audio::AudioBus bus) const {
        const AudioBusMix& b = (*this)[bus];
        return b.muted ? 0.0F : b.volume;
    }
};

// Largest accepted bus volume (linear; +12 dB).
inline constexpr float k_max_bus_volume = 4.0F;
// Version written into scene files' "audio_mix" block.
inline constexpr int k_audio_mix_version = 1;

// The scene's mix (unity, unmuted when none was set).
[[nodiscard]] AudioMix audio_mix(const entt::registry& registry);
// The scene's mix for writing (created with the defaults on first use).
[[nodiscard]] AudioMix& audio_mix_mut(entt::registry& registry);

// {"master": {"volume", "muted"}, "music": {...}, ...} (no version; scene_io adds it).
[[nodiscard]] nlohmann::json encode_audio_mix(const AudioMix& mix);
// Merges `value` ({<bus>: {volume?, muted?}}, any subset of buses) into
// `mix` through core::JsonFields: `strict` rejects unknown buses and fields
// (remote); files decode leniently. `mix` is untouched on error.
[[nodiscard]] std::expected<void, core::Error> apply_audio_mix_json(AudioMix& mix, const nlohmann::json& value,
                                                                    bool strict);

} // namespace engine::scene
