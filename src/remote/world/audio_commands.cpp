// audio.mix / audio.set_mix — the scene's audio bus mix (ROADMAP A14.3,
// issue #336; engine/scene/audio_mix.hpp): a volume and a mute per bus,
// saved with the scene and pushed into the audio engine every frame.

#include <nlohmann/json.hpp>

#include "engine/scene/audio_mix.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

RpcResult audio_mix(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    return Json{{"buses", scene::encode_audio_mix(scene::audio_mix(ctx.scene->registry()))}};
}

RpcResult audio_set_mix(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    const Json* buses = f.raw("buses");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (buses == nullptr || buses->is_null()) {
        return bad_params("buses: required, {<bus>: {volume?, muted?}} for any of master, music, sfx, "
                          "ui, ambience");
    }
    scene::AudioMix& mix = scene::audio_mix_mut(ctx.scene->registry());
    if (auto ok = scene::apply_audio_mix_json(mix, *buses, /*strict=*/true); !ok) {
        return bad_params(ok.error().message);
    }
    return Json{{"buses", scene::encode_audio_mix(mix)}};
}

} // namespace

void register_audio_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("audio.mix",
                      "The scene's audio bus mix: {} -> {buses: {master|music|sfx|ui|ambience: "
                      "{volume, muted}}}.",
                      [ctx](const Json& p) { return audio_mix(*ctx, p); });
    server.add_method("audio.set_mix",
                      "Set bus volumes / mutes (saved with the scene): {buses: {<bus>: {volume? "
                      "(0..4, linear), muted?}}} -> {buses}.",
                      [ctx](const Json& p) { return audio_set_mix(*ctx, p); });
}

} // namespace engine::remote::world
