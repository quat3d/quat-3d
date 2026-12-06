// Node animation (#302): Animator clocks, and clip channels that target a
// model's non-joint nodes, written into their entities' local transforms
// before transform propagation, and morph-target weights channels, written
// into the MorphWeights of the node's primitives. Skins pose their joints in
// animation_system.cpp.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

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
    for (const MorphWeightBinding& m : rt.morphs) {
        for (const entt::entity e : m.entities) {
            if (!registry.valid(e) || !registry.all_of<MorphWeights>(e)) return false;
        }
    }
    return true;
}

// The primitives of `root`'s model instancing glTF node `node` that carry
// morph weights.
[[nodiscard]] std::vector<entt::entity> morph_holders(const entt::registry& registry,
                                                      entt::entity root, const ModelNode& model,
                                                      int node) {
    std::vector<entt::entity> out;
    playback::for_each_in_model(registry, root, [&](entt::entity e) {
        const auto* src = registry.try_get<MeshSource>(e);
        if (src != nullptr && src->gltf_node == node && src->gltf_path == model.gltf &&
            registry.all_of<MorphWeights>(e)) {
            out.push_back(e);
        }
    });
    return out;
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
    std::vector<int> weight_targets;
    for (const ClipHandle& clip : clips) {
        if (!playback::playable(clip)) continue;
        for (const animation::AnimChannel& ch : clip->channels) {
            (ch.path == animation::AnimPath::weights ? weight_targets : targets)
                .push_back(ch.target_node);
        }
    }
    for (std::vector<int>* v : {&targets, &weight_targets}) {
        std::sort(v->begin(), v->end());
        v->erase(std::unique(v->begin(), v->end()), v->end());
    }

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
    // Morph weights after the transforms. Their rest is the node's default
    // weights from the file (ModelNode::rest_weights), not what the
    // primitives hold now: a rebind mid-clip would freeze them mid-motion.
    // Primitives without one (code-built) rest at what they hold.
    for (const int node : weight_targets) {
        MorphWeightBinding m;
        m.node = node;
        m.entities = morph_holders(registry, root, model, node);
        if (m.entities.empty()) continue;
        const std::vector<float>& now = registry.get<MorphWeights>(m.entities.front()).weights;
        const auto it = std::lower_bound(
            node_entities.begin(), node_entities.end(), node,
            [](const std::pair<int, entt::entity>& a, int n) { return a.first < n; });
        const ModelNode* owner = it != node_entities.end() && it->first == node
                                     ? &registry.get<ModelNode>(it->second)
                                     : nullptr;
        const std::vector<float>& rest =
            owner != nullptr && owner->rest_weights.size() == now.size() ? owner->rest_weights : now;
        m.first = static_cast<std::uint32_t>(rt.rest.size());
        m.count = static_cast<std::uint32_t>(now.size());
        for (const float w : rest) {
            rt.rest.push_back(
                {glm::vec3(w, 0.0F, 0.0F), glm::quat(1.0F, 0.0F, 0.0F, 0.0F), glm::vec3(1.0F)});
        }
        rt.morphs.push_back(std::move(m));
    }
}

[[nodiscard]] const MorphWeightBinding* morph_of(const ModelAnimationRuntime& rt, int node) {
    const auto it = std::lower_bound(rt.morphs.begin(), rt.morphs.end(), node,
                                     [](const MorphWeightBinding& m, int n) { return m.node < n; });
    return it != rt.morphs.end() && it->node == node ? &*it : nullptr;
}

// The nodes' pose at `time` (transforms, then morph weights): rest values
// for whatever the clip leaves alone.
[[nodiscard]] std::vector<JointPose> sample_nodes(ModelAnimationRuntime& rt,
                                                  const ClipHandle& clip, float time) {
    std::vector<JointPose> pose = rt.rest;
    if (!playback::playable(clip)) return pose;
    const animation::AnimClipAsset& c = *clip;
    for (const animation::AnimChannel& ch : c.channels) {
        if (ch.path == animation::AnimPath::weights) {
            const MorphWeightBinding* m = morph_of(rt, ch.target_node);
            if (m == nullptr || ch.sampler >= c.samplers.size()) continue;
            rt.weights.assign(m->count, 0.0F);
            for (std::uint32_t i = 0; i < m->count; ++i) {
                rt.weights[i] = pose[m->first + i].translation.x;
            }
            c.samplers[ch.sampler].sample_weights(time, rt.weights);
            for (std::uint32_t i = 0; i < m->count; ++i) {
                pose[m->first + i].translation.x = rt.weights[i];
            }
            continue;
        }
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
    // A disabled model (E8.4b) holds its pose: its clock does not advance.
    for (auto [e, anim] : registry.view<Animator>(entt::exclude<Disabled>).each()) {
        playback::advance_clock(anim, dt);

        const auto* model = registry.try_get<ModelNode>(e);
        if (model == nullptr || !model->model_root) continue; // drives a single skin
        ModelAnimationRuntime& rt = registry.get_or_emplace<ModelAnimationRuntime>(e);
        if (!binding_current(registry, rt, anim)) bind_nodes(registry, e, *model, clip_set(anim), rt);
        if (rt.rest.empty()) continue;

        const auto sample = [&rt](const ClipHandle& clip, float time) {
            return sample_nodes(rt, clip, time);
        };
        const std::vector<JointPose> pose =
            playback::animate(sample, rt.rest.size(), anim, rt.pose, dt);
        for (std::size_t i = 0; i < rt.entities.size(); ++i) {
            registry.get<Transform>(rt.entities[i]).local = animation::joint_matrix(pose[i]);
        }
        for (const MorphWeightBinding& m : rt.morphs) {
            for (const entt::entity holder : m.entities) {
                std::vector<float>& w = registry.get<MorphWeights>(holder).weights;
                w.resize(m.count);
                for (std::uint32_t i = 0; i < m.count; ++i) w[i] = pose[m.first + i].translation.x;
            }
        }
    }
}

} // namespace engine::scene
