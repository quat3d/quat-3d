// Scene-level audio mix — see include/engine/scene/audio_mix.hpp.

#include "engine/scene/audio_mix.hpp"

#include <string>

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"

namespace engine::scene {

AudioMix audio_mix(const entt::registry& registry) {
    const auto* m = registry.ctx().find<AudioMix>();
    return m != nullptr ? *m : AudioMix{};
}

AudioMix& audio_mix_mut(entt::registry& registry) {
    if (auto* m = registry.ctx().find<AudioMix>()) return *m;
    return registry.ctx().emplace<AudioMix>();
}

nlohmann::json encode_audio_mix(const AudioMix& mix) {
    nlohmann::json out = nlohmann::json::object();
    for (std::size_t i = 0; i < audio::bus_count; ++i) {
        out[std::string(audio::bus_names[i])] = {{"volume", mix.buses[i].volume}, {"muted", mix.buses[i].muted}};
    }
    return out;
}

std::expected<void, core::Error> apply_audio_mix_json(AudioMix& mix, const nlohmann::json& value,
                                                      bool strict) {
    AudioMix next = mix;
    core::JsonFields f(value, "audio_mix", strict);
    for (std::size_t i = 0; i < audio::bus_count; ++i) {
        const std::string_view name = audio::bus_names[i];
        f.known({name});
        const nlohmann::json* bus = f.raw(name);
        if (bus == nullptr || bus->is_null()) continue;
        core::JsonFields b(*bus, "audio_mix." + std::string(name), strict);
        b.number("volume", next.buses[i].volume, 0.0F, k_max_bus_volume).boolean("muted", next.buses[i].muted);
        if (auto ok = b.finish(); !ok) return ok;
    }
    if (auto ok = f.finish(); !ok) return ok;
    mix = next;
    return {};
}

} // namespace engine::scene
