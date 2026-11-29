// PrecipitationRuntime: lightning strikes and thunder (R13.2). The schedule,
// bolts, flash envelope and thunder timing are engine::weather's
// (lightning.hpp); this file keeps the active strikes and plays thunder.

#include <algorithm>
#include <cstdio>

#include "app/precipitation_runtime.hpp"
#include "engine/audio/audio_engine.hpp"
#include "engine/scene/scene.hpp"

namespace quat::app {

namespace w = engine::weather;

namespace {

constexpr std::uint32_t kScheduleSeed = 0x7C1B5E03U;
constexpr const char*   kThunderClip = "assets/audio/weather/thunder.wav";
// QUAT_STRIKE's strike: inside a downpour's ~1 km visibility, so the channel
// itself (not only its scattered glow) shows.
constexpr float         kForcedDistanceM = 700.0F;

} // namespace

void PrecipitationRuntime::add_strike(const w::LightningStrike& strike) {
    ActiveStrike a;
    a.strike = strike;
    a.bolt = w::build_bolt(strike);
    strikes_.push_back(std::move(a));
    ++strike_count_;
    // Thunder after the sound's travel time; farther: quieter and lower.
    Thunder t;
    t.due_s = strike.time_s + static_cast<double>(w::thunder_delay_s(strike.distance_m));
    t.gain = w::thunder_gain(strike.distance_m);
    t.pitch = std::clamp(1.1F - strike.distance_m / (2.0F * w::k_lightning_max_distance_m), 0.6F, 1.1F);
    thunder_.push_back(t);
}

void PrecipitationRuntime::advance_lightning(const PrecipitationPrepareInputs& in, bool enabled) {
    const double now = sim_time_s_;
    const double before = now - static_cast<double>(std::max(in.sim_dt, 0.0F));
    // Strikes end after their flash.
    std::erase_if(strikes_, [now](const ActiveStrike& s) {
        return now - s.strike.time_s > static_cast<double>(w::k_lightning_duration_s);
    });
    if (!enabled || in.weather == nullptr || in.cam == nullptr) {
        requests_.clear();
        return;
    }
    const glm::vec3 camera = in.cam->position;
    const float ground_y = camera.y - 1.7F;
    const float cloud_base = std::max(in.cloud_bottom_km * 1000.0F, 300.0F);
    const glm::mat4 inv_view = glm::inverse(in.cam->view);
    glm::vec2 ahead(-inv_view[2].x, -inv_view[2].z);
    if (glm::length(ahead) < 1e-4F) ahead = {0.0F, -1.0F};
    for (const w::LightningStrike& s :
         w::strikes_between(kScheduleSeed, w::sanitized(*in.weather).lightning, before, now, camera,
                            ground_y, cloud_base)) {
        add_strike(s);
    }
    // weather.strike requests and the QUAT_STRIKE render: struck now, so the
    // first return stroke is this frame's flash.
    for (const engine::scene::LightningRequest& req : requests_) {
        w::LightningStrike s = w::make_strike(req.seed, static_cast<std::int64_t>(request_counter_++), now,
                                              camera, ground_y, cloud_base,
                                              req.bearing ? req.bearing : std::optional<glm::vec2>(ahead));
        if (req.distance_m > 0.0F) {
            const glm::vec2 dir = glm::normalize(glm::vec2(s.ground.x - camera.x, s.ground.z - camera.z));
            const glm::vec2 move = dir * req.distance_m - glm::vec2(s.ground.x - camera.x, s.ground.z - camera.z);
            s.ground += glm::vec3(move.x, 0.0F, move.y);
            s.cloud += glm::vec3(move.x, 0.0F, move.y);
            s.distance_m = req.distance_m;
        }
        add_strike(s);
    }
    requests_.clear();
    if (forced_frame_ && frame_count_ == *forced_frame_) {
        w::LightningStrike s = w::make_strike(forced_seed_, 0, now, camera, ground_y, cloud_base, ahead);
        const glm::vec2 dir = glm::normalize(ahead);
        const glm::vec3 shift = glm::vec3(camera.x + dir.x * kForcedDistanceM, ground_y,
                                          camera.z + dir.y * kForcedDistanceM) - s.ground;
        s.ground += shift;
        s.cloud += shift;
        s.distance_m = kForcedDistanceM;
        add_strike(s);
    }
}

void PrecipitationRuntime::play_thunder() {
    const double now = sim_time_s_;
    if (audio_ == nullptr) {
        std::erase_if(thunder_, [now](const Thunder& t) { return t.due_s <= now; });
        return;
    }
    if (!thunder_loaded_ && !thunder_failed_) {
        for (engine::audio::SoundHandle& voice : thunder_voices_) {
            engine::audio::SoundDesc desc;
            desc.path = kThunderClip;
            desc.bus = engine::audio::AudioBus::ambience;
            auto sound = audio_->load(desc);
            if (!sound) {
                std::fprintf(stderr, "[warn] thunder: %s\n", sound.error().message.c_str());
                thunder_failed_ = true;
                break;
            }
            voice = *sound;
        }
        thunder_loaded_ = !thunder_failed_;
    }
    for (const Thunder& t : thunder_) {
        if (t.due_s > now || !thunder_loaded_) continue;
        const engine::audio::SoundHandle voice = thunder_voices_[next_voice_];
        next_voice_ = (next_voice_ + 1) % thunder_voices_.size();
        audio_->set_volume(voice, t.gain);
        audio_->set_pitch(voice, t.pitch);
        audio_->play(voice);
    }
    std::erase_if(thunder_, [now](const Thunder& t) { return t.due_s <= now; });
}

} // namespace quat::app
