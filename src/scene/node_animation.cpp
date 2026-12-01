// Node animation (#302): Animator clocks, and clip channels that target a
// model's non-joint nodes, written into their entities' local transforms
// before transform propagation. Skins pose their joints in
// animation_system.cpp.

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/animation/animator.hpp"
#include "engine/scene/animation_system.hpp"
#include "engine/scene/components.hpp"
#include "scene/animation_playback.hpp"

namespace engine::scene {

namespace {

using animation::JointPose;
using playback::ClipHandle;

// The playing clip, when it is not in the Animator's list (set from code).
[[nodiscard]] bool extra_clip(const Animator& anim) {
    return anim.clip.valid() &&
           std::none_of(anim.clips.begin(), anim.clips.end(),
                        [&](const ClipHandle& c) { return c.id() == anim.clip.id(); });
}

// Every clip the Animator can play: its list, plus an extra playing clip.
[[nodiscard]] std::vector<ClipHandle> clip_set(const Animator& anim) {
    std::vector<ClipHandle> clips = anim.clips;
    if (extra_clip(anim)) clips.push_back(anim.clip);
    return clips;
}

[[nodiscard]] std::vector<asset::AssetId> ids_of(const std::vector<ClipHandle>& clips) {
    std::vector<asset::AssetId> ids;
    ids.reserve(clips.size());
    for (const ClipHandle& c : clips) ids.push_back(c.id());
    return ids;
}

// `ids` names exactly clip_set(anim), without building it.
[[nodiscard]] bool same_clips(const std::vector<asset::AssetId>& ids, const Animator& anim) {
    const bool extra = extra_clip(anim);
    if (ids.size() != anim.clips.size() + (extra ? 1U : 0U)) return false;
    for (std::size_t i = 0; i < anim.clips.size(); ++i) {
        if (ids[i] != anim.clips[i].id()) return false;
    }
    return !extra || ids.back() == anim.clip.id();
}

// The runtime still describes the model: same clips, same live entities.
[[nodiscard]] bool binding_current(const entt::registry& registry, const ModelAnimationRuntime& rt,
                                   const Animator& anim) {
    if (!same_clips(rt.clip_ids, anim)) return false;
    for (std::size_t i = 0; i < rt.entities.size(); ++i) {
        const entt::entity e = rt.entities[i];
        if (!registry.valid(e)) return false;
        const auto* mn = registry.try_get<ModelNode>(e);
        if (mn == nullptr || mn->node != rt.nodes[i] || !registry.all_of<Transform>(e)) return false;
    }
    return true;
}

// Gathers the non-joint nodes of `root`'s model that any of `clips` animates.
// Joints are left to the skins, which pose them with transitions and foot IK.
void bind_nodes(const entt::registry& registry, entt::entity root, const ModelNode& model,
                const std::vector<ClipHandle>& clips, ModelAnimationRuntime& rt) {
    std::vector<std::pair<int, entt::entity>> node_entities;
    std::vector<int> joints;
    playback::for_each_in_model(registry, root, [&](entt::entity e) {
        if (const auto* mn = registry.try_get<ModelNode>(e);
            mn != nullptr && mn->node >= 0 && mn->gltf == model.gltf && registry.all_of<Transform>(e)) {
            node_entities.emplace_back(mn->node, e);
        }
        if (const auto* sm = registry.try_get<SkinnedMesh>(e);
            sm != nullptr && sm->skeleton.valid() && sm->skeleton.is_loaded()) {
            for (const animation::Joint& j : sm->skeleton->joints) joints.push_back(j.node);
        }
    });
    // The first entity per node in walk order (an instanced primitive's
    // parts share their node's index in MeshSource only, not ModelNode).
    std::stable_sort(node_entities.begin(), node_entities.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    node_entities.erase(std::unique(node_entities.begin(), node_entities.end(),
                                    [](const auto& a, const auto& b) { return a.first == b.first; }),
                        node_entities.end());
    std::sort(joints.begin(), joints.end());

    std::vector<int> targets;
    for (const ClipHandle& clip : clips) {
        if (!playback::playable(clip)) continue;
        for (const animation::AnimChannel& ch : clip->channels) targets.push_back(ch.target_node);
    }
    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());

    rt = ModelAnimationRuntime{};
    rt.clip_ids = ids_of(clips);
    for (const int node : targets) {
        if (std::binary_search(joints.begin(), joints.end(), node)) continue;
        const auto it = std::lower_bound(
            node_entities.begin(), node_entities.end(), node,
            [](const std::pair<int, entt::entity>& a, int n) { return a.first < n; });
        if (it == node_entities.end() || it->first != node) continue; // not spawned
        const ModelNode& mn = registry.get<ModelNode>(it->second);
        rt.nodes.push_back(node);
        rt.entities.push_back(it->second);
        rt.rest.push_back({mn.rest_translation, mn.rest_rotation, mn.rest_scale});
    }
}

// The nodes' pose at `time`: rest values for whatever the clip leaves alone.
[[nodiscard]] std::vector<JointPose> sample_nodes(const ModelAnimationRuntime& rt,
                                                  const ClipHandle& clip, float time) {
    std::vector<JointPose> pose = rt.rest;
    if (!playback::playable(clip)) return pose;
    const animation::AnimClipAsset& c = *clip;
    for (const animation::AnimChannel& ch : c.channels) {
        const auto it = std::lower_bound(rt.nodes.begin(), rt.nodes.end(), ch.target_node);
        if (it == rt.nodes.end() || *it != ch.target_node || ch.sampler >= c.samplers.size()) {
            continue;
        }
        animation::apply_channel(c.samplers[ch.sampler], ch.path, time,
                                 pose[static_cast<std::size_t>(it - rt.nodes.begin())]);
    }
    return pose;
}

} // namespace

void node_animation_system(entt::registry& registry, float dt) {
    for (auto [e, anim] : registry.view<Animator>().each()) {
        playback::advance_clock(anim, dt);

        const auto* model = registry.try_get<ModelNode>(e);
        if (model == nullptr || !model->model_root) continue; // drives a single skin
        ModelAnimationRuntime& rt = registry.get_or_emplace<ModelAnimationRuntime>(e);
        if (!binding_current(registry, rt, anim)) bind_nodes(registry, e, *model, clip_set(anim), rt);
        if (rt.nodes.empty()) continue;

        const auto sample = [&rt](const ClipHandle& clip, float time) {
            return sample_nodes(rt, clip, time);
        };
        const std::vector<JointPose> pose =
            playback::animate(sample, rt.nodes.size(), anim, rt.pose, dt);
        for (std::size_t i = 0; i < rt.entities.size(); ++i) {
            registry.get<Transform>(rt.entities[i]).local = animation::joint_matrix(pose[i]);
        }
    }
}

} // namespace engine::scene
