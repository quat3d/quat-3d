#pragma once

// Clip playback shared by the skin and node animation passes (private to
// src/scene): clock advance, and posing with clip-switch transitions over any
// pose layout. A pose source is a callable
//   std::vector<JointPose>(const ClipHandle& clip, float time)
// returning the layout's rest pose when `clip` is not playable, so a skin
// (one entry per joint) and a model's animated nodes (one per node) share the
// same inertialization and crossfade logic.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "engine/animation/animator.hpp"
#include "engine/scene/animation_system.hpp"
#include "engine/scene/components.hpp"

namespace engine::scene::playback {

using animation::JointPose;
using ClipHandle = asset::AssetHandle<animation::AnimClipAsset>;

[[nodiscard]] inline bool playable(const ClipHandle& clip) {
    return clip.valid() && clip.is_loaded() && clip->valid();
}

[[nodiscard]] inline float wrap_time(float time, float duration, bool looping) {
    if (!(duration > 0.0F)) return time;
    if (looping) {
        time = std::fmod(time, duration);
        return time < 0.0F ? time + duration : time;
    }
    return std::clamp(time, 0.0F, duration);
}

// The Animator's clock: once per tick, before anything samples it.
inline void advance_clock(Animator& anim, float dt) {
    if (playable(anim.clip)) {
        anim.time = wrap_time(anim.time + dt * anim.speed, anim.clip->duration, anim.looping);
    }
}

// Starts a transition after `anim.clip` replaced `rt.playing`; returns this
// tick's pose when the transition already sampled it. A switch during a
// running transition always inertializes from the last output pose (which
// carries that transition's state), so it never pops: a crossfade would
// restart from the pure outgoing clip and drop the running offset.
template <typename Sample>
[[nodiscard]] std::vector<JointPose> begin_switch(const Sample& sample, std::size_t count,
                                                  const Animator& anim, AnimationRuntime& rt,
                                                  float dt) {
    const bool transitioning = rt.inertializer.active() || rt.fade_from.valid();
    if (!(anim.blend_time > 0.0F)) { // a cut
        rt.inertializer.reset();
        rt.fade_from = {};
        return {};
    }
    if (anim.blend_mode == animation::BlendMode::crossfade && !transitioning) {
        if (!playable(rt.playing)) return {};
        rt.fade_from = rt.playing;
        rt.fade_time = rt.playing_time;
        rt.fade_elapsed = 0.0F;
        rt.fade_duration = anim.blend_time;
        return {};
    }
    if (rt.last_pose.size() != count || rt.prev_pose.size() != count) {
        rt.inertializer.reset(); // no history yet: a cut
        rt.fade_from = {};
        return {};
    }
    rt.fade_from = {}; // its blend lives on in last_pose, now the source
    const float duration = playable(anim.clip) ? anim.clip->duration : 0.0F;
    std::vector<JointPose> now = sample(anim.clip, anim.time);
    const std::vector<JointPose> before =
        sample(anim.clip, wrap_time(anim.time - dt * anim.speed, duration, anim.looping));
    rt.inertializer.begin(rt.last_pose, rt.prev_pose, rt.last_dt, before, now, dt,
                          anim.blend_time);
    rt.inertializer.advance(dt);
    return now;
}

// This tick's pose for `anim` (whose clock already advanced), applying any
// running transition, and the runtime's history update. `count` is the
// layout's entry count.
template <typename Sample>
[[nodiscard]] std::vector<JointPose> animate(const Sample& sample, std::size_t count,
                                             const Animator& anim, AnimationRuntime& rt,
                                             float dt) {
    // The outgoing clip keeps its own clock while it fades out.
    if (rt.fade_from.valid()) {
        rt.fade_elapsed += dt;
        rt.fade_time = wrap_time(rt.fade_time + dt * anim.speed,
                                 playable(rt.fade_from) ? rt.fade_from->duration : 0.0F,
                                 anim.looping);
        if (rt.fade_elapsed >= rt.fade_duration) rt.fade_from = {};
    }
    if (rt.inertializer.active()) rt.inertializer.advance(dt);

    std::vector<JointPose> pose;
    const bool switched = rt.playing.valid() && anim.clip.id() != rt.playing.id();
    if (switched) {
        // The previous clip's clock, as if it had played this tick too.
        rt.playing_time = wrap_time(rt.playing_time + dt * anim.speed,
                                    playable(rt.playing) ? rt.playing->duration : 0.0F,
                                    anim.looping);
        pose = begin_switch(sample, count, anim, rt, dt);
    }
    if (pose.empty()) pose = sample(anim.clip, anim.time);

    if (rt.fade_from.valid() && rt.fade_duration > 0.0F) {
        const float w = std::clamp(rt.fade_elapsed / rt.fade_duration, 0.0F, 1.0F);
        pose = animation::blend_poses(sample(rt.fade_from, rt.fade_time), pose, w);
    }
    rt.inertializer.apply(pose);
    rt.playing = anim.clip;
    rt.playing_time = anim.time;

    std::swap(rt.prev_pose, rt.last_pose); // reuse both buffers
    rt.last_pose.assign(pose.begin(), pose.end());
    rt.last_dt = dt;
    return pose;
}

} // namespace engine::scene::playback

namespace engine::scene::playback {

// Visits `root` and every entity below it that belongs to the same model:
// the walk does not enter another model's root (a ModelNode marked
// model_root, or an entity with its own Animator), so a model parented under
// another one's bone keeps its own nodes.
template <typename Fn>
void for_each_in_model(const entt::registry& registry, entt::entity root, Fn&& fn) {
    std::vector<entt::entity> stack{root};
    for (std::size_t guard = 0; !stack.empty() && guard < 1'000'000; ++guard) {
        const entt::entity e = stack.back();
        stack.pop_back();
        fn(e);
        const auto* kids = registry.try_get<Children>(e);
        if (kids == nullptr) continue;
        for (const entt::entity k : kids->entities) {
            if (!registry.valid(k) || registry.all_of<Animator>(k)) continue;
            if (const auto* mn = registry.try_get<ModelNode>(k); mn != nullptr && mn->model_root) {
                continue;
            }
            stack.push_back(k);
        }
    }
}

} // namespace engine::scene::playback
