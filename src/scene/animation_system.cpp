// Skin animation: each skin posed by the Animator that drives it, with clip
// transitions, foot placement, its joints' entities and skinning matrices
// (Phase 5, G8, #301 / #302). The node pass and the clocks live in
// node_animation.cpp; animation_system.hpp gives the tick order.

#include "engine/scene/animation_system.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "scene/animation_playback.hpp"

namespace engine::scene {

namespace {

using animation::JointPose;
using playback::ClipHandle;

// The entity and its ancestors: colliders foot probes must not hit.
// Everything the character owns, which foot probes must not stand on: the
// whole subtree of its top-most ancestor carrying a CharacterController or
// RigidBody (else of its hierarchy root), so weapon, shield or prop colliders
// parented under it are skipped too.
void probe_ignores(const entt::registry& registry, entt::entity e,
                   std::vector<entt::entity>& out) {
    out.clear();
    entt::entity anchor = entt::null;
    entt::entity top = e;
    std::size_t guard = 0;
    for (entt::entity a = e; a != entt::null && guard++ < 4096;) {
        top = a;
        if (registry.any_of<CharacterController, RigidBody>(a)) anchor = a;
        const auto* parent = registry.try_get<Parent>(a);
        a = parent != nullptr && registry.valid(parent->entity) ? parent->entity : entt::null;
    }
    out.push_back(anchor != entt::null ? anchor : top);
    for (std::size_t i = 0; i < out.size() && out.size() < 4096; ++i) {
        if (const auto* kids = registry.try_get<Children>(out[i])) {
            for (const entt::entity k : kids->entities) {
                if (registry.valid(k)) out.push_back(k);
            }
        }
    }
}

void place_feet(entt::registry& registry, entt::entity e, const FootIK& fik,
                const animation::SkeletonAsset& skeleton, std::vector<JointPose>& pose,
                const glm::mat4& root, std::span<const glm::mat4> offsets, AnimationRuntime& rt,
                const FootGroundProbe& ground, float dt) {
    const std::string names = fik.pelvis + '|' + fik.left_foot + '|' + fik.right_foot;
    if (rt.foot_rig_skeleton != &skeleton || rt.foot_rig_names != names) {
        rt.foot_rig = animation::find_foot_rig(skeleton, fik.pelvis, fik.left_foot,
                                               fik.right_foot, root);
        rt.foot_rig_skeleton = &skeleton;
        rt.foot_rig_names = names;
        rt.feet = {};
    }
    if (!rt.foot_rig.valid()) return;

    animation::FootPlacementSettings settings;
    settings.ray_up = fik.ray_up;
    settings.ray_down = fik.ray_down;
    settings.max_adjust = fik.max_adjust;
    settings.max_foot_angle = glm::radians(fik.max_foot_angle);
    settings.smoothing = fik.smoothing;

    if (ground) probe_ignores(registry, e, rt.probe_ignore);
    const animation::GroundProbe probe =
        ground ? animation::GroundProbe([&](const glm::vec3& origin, float length) {
            return ground(origin, length, rt.probe_ignore);
        })
               : animation::GroundProbe{};
    rt.foot_result = animation::apply_foot_placement(skeleton, pose, root, rt.foot_rig, settings,
                                                     probe, rt.feet, dt, offsets);
}


[[nodiscard]] entt::entity parent_of(const entt::registry& registry, entt::entity e) {
    const auto* p = registry.try_get<Parent>(e);
    return p != nullptr && p->entity != entt::null && registry.valid(p->entity) ? p->entity
                                                                                : entt::null;
}

// The Animator driving a skin: its own, else the nearest ancestor's.
[[nodiscard]] entt::entity driver_of(const entt::registry& registry, entt::entity e) {
    std::size_t guard = 0;
    for (entt::entity a = e; a != entt::null && guard++ < 4096; a = parent_of(registry, a)) {
        if (registry.all_of<Animator>(a)) return a;
    }
    return entt::null;
}

// The root of the spawned model a skin belongs to: the nearest ancestor (or
// the entity) whose ModelNode is a model root of the skin's glTF file.
[[nodiscard]] entt::entity model_root_of(const entt::registry& registry, entt::entity e) {
    const auto* src = registry.try_get<MeshSource>(e);
    std::size_t guard = 0;
    for (entt::entity a = e; a != entt::null && guard++ < 4096; a = parent_of(registry, a)) {
        const auto* mn = registry.try_get<ModelNode>(a);
        if (mn == nullptr || !mn->model_root) continue;
        return src == nullptr || src->gltf_path == mn->gltf ? a : entt::null;
    }
    return entt::null;
}

[[nodiscard]] bool joints_bound(const entt::registry& registry,
                                const animation::SkeletonAsset& skeleton,
                                const AnimationRuntime& rt) {
    if (rt.bound_skeleton != &skeleton || rt.joint_entities.size() != skeleton.joints.size()) {
        return false;
    }
    if (rt.model_root != entt::null && !registry.valid(rt.model_root)) return false;
    for (std::size_t j = 0; j < rt.joint_entities.size(); ++j) {
        const entt::entity je = rt.joint_entities[j];
        if (je == entt::null) continue;
        const auto* mn = registry.valid(je) ? registry.try_get<ModelNode>(je) : nullptr;
        if (mn == nullptr || mn->node != skeleton.joints[j].node) return false;
    }
    return true;
}

// Binds each joint to the entity of its glTF node in the skin's model. A skin
// outside a spawned model (an older scene, or code-built) stays unbound and
// uses its skeleton's stored hierarchy.
void bind_joints(const entt::registry& registry, entt::entity e,
                 const animation::SkeletonAsset& skeleton, AnimationRuntime& rt) {
    rt.bound_skeleton = &skeleton;
    rt.joint_entities.assign(skeleton.joints.size(), entt::null);
    rt.model_root = model_root_of(registry, e);
    if (rt.model_root == entt::null) return;
    const std::string& gltf = registry.get<ModelNode>(rt.model_root).gltf;
    std::vector<std::pair<int, entt::entity>> nodes;
    playback::for_each_in_model(registry, rt.model_root, [&](entt::entity n) {
        if (const auto* mn = registry.try_get<ModelNode>(n);
            mn != nullptr && mn->node >= 0 && mn->gltf == gltf && registry.all_of<Transform>(n)) {
            nodes.emplace_back(mn->node, n);
        }
    });
    std::stable_sort(nodes.begin(), nodes.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t j = 0; j < skeleton.joints.size(); ++j) {
        const auto it = std::lower_bound(
            nodes.begin(), nodes.end(), skeleton.joints[j].node,
            [](const std::pair<int, entt::entity>& a, int n) { return a.first < n; });
        if (it != nodes.end() && it->first == skeleton.joints[j].node) rt.joint_entities[j] = it->second;
    }
}

// The live transform of the nodes above each joint (Joint::parent_offset's
// meaning, read from the entities): a root joint's parent world relative to
// `root` (the glTF scene's frame in the world, which must be invertible),
// or the locals of the non-joint nodes between a joint and its parent joint.
// Unbound joints keep their stored offset.
void live_offsets(const entt::registry& registry, const animation::SkeletonAsset& skeleton,
                  const AnimationRuntime& rt, const glm::mat4& root, std::vector<glm::mat4>& out) {
    const std::size_t n = skeleton.joints.size();
    out.resize(n);
    const glm::mat4 inverse_root = glm::inverse(root);
    for (std::size_t j = 0; j < n; ++j) {
        const animation::Joint& joint = skeleton.joints[j];
        out[j] = joint.parent_offset;
        const entt::entity je = rt.joint_entities[j];
        if (je == entt::null) continue;
        const entt::entity p = parent_of(registry, je);
        if (joint.parent < 0) {
            const glm::mat4 parent_world =
                p != entt::null && registry.all_of<Transform>(p) ? registry.get<Transform>(p).world
                                                                 : glm::mat4(1.0F);
            out[j] = inverse_root * parent_world;
            continue;
        }
        const entt::entity pj = rt.joint_entities[static_cast<std::size_t>(joint.parent)];
        if (pj == entt::null) continue;
        glm::mat4 between(1.0F);
        entt::entity a = p;
        for (std::size_t guard = 0; a != entt::null && a != pj && guard < 4096; ++guard) {
            const auto* t = registry.try_get<Transform>(a);
            if (t == nullptr) break;
            between = t->local * between;
            a = parent_of(registry, a);
        }
        if (a == pj) out[j] = between; // else the hierarchy was edited: keep the stored one
    }
}

// This tick's pose of a skin: from its driving Animator, else the bind pose.
[[nodiscard]] std::vector<JointPose> skin_pose(const animation::SkeletonAsset& skeleton,
                                               const Animator* anim, AnimationRuntime& rt,
                                               float dt) {
    if (anim == nullptr) return animation::bind_pose(skeleton);
    const auto sample = [&skeleton](const ClipHandle& clip, float time) {
        return playback::playable(clip) ? animation::sample_local_pose(skeleton, *clip, time)
                                        : animation::bind_pose(skeleton);
    };
    return playback::animate(sample, skeleton.joints.size(), *anim, rt, dt);
}

// The glTF scene's frame in the world for a skin: its entity's world times
// the load-time offset to it. Skinned draws use an identity model matrix, so
// this and the joints' ancestors place (and move) the model.
[[nodiscard]] glm::mat4 skin_root(const entt::registry& registry, entt::entity e) {
    return registry.get<Transform>(e).world * registry.get<SkinnedMesh>(e).root_transform;
}

// Whether `m` has a usable inverse (a zero or collapsed scale has none).
[[nodiscard]] bool invertible(const glm::mat4& m) {
    const float det = glm::determinant(glm::mat3(m));
    return std::isfinite(det) && std::abs(det) > 1e-12F;
}

// The joints' entities follow the pose, so whatever hangs off a bone (a
// helmet, a weapon, another skin's joints) moves with it this tick.
void write_joint_locals(entt::registry& registry, const AnimationRuntime& rt,
                        std::span<const JointPose> pose) {
    for (std::size_t j = 0; j < rt.joint_entities.size() && j < pose.size(); ++j) {
        if (rt.joint_entities[j] == entt::null) continue;
        registry.get<Transform>(rt.joint_entities[j]).local = animation::joint_matrix(pose[j]);
    }
}

// A skin's matrices, joint world * inverse bind (glTF 2.0 3.7.3). A bound
// skin reads its joints' live worlds, which every skin of the model wrote
// this tick; an unbound one composes its pose over its stored hierarchy. A
// bound skin missing a joint's entity composes over live offsets, and keeps
// its last matrices while its frame is degenerate.
void skinning_matrices(const entt::registry& registry, const animation::SkeletonAsset& skeleton,
                       const AnimationRuntime& rt, const std::vector<JointPose>& pose,
                       const glm::mat4& root, std::vector<glm::mat4>& scratch,
                       std::vector<glm::mat4>& out) {
    if (rt.model_root == entt::null) {
        out = animation::pose_skinning_matrices(skeleton, pose, root);
        return;
    }
    const bool complete = std::none_of(rt.joint_entities.begin(), rt.joint_entities.end(),
                                       [](entt::entity je) { return je == entt::null; });
    if (complete) {
        out.resize(skeleton.joints.size());
        for (std::size_t j = 0; j < out.size(); ++j) {
            out[j] = registry.get<Transform>(rt.joint_entities[j]).world *
                     skeleton.joints[j].inverse_bind;
        }
        return;
    }
    if (!invertible(root)) return;
    scratch.clear();
    live_offsets(registry, skeleton, rt, root, scratch);
    out = animation::pose_skinning_matrices(skeleton, pose, root, scratch);
}

// One skin's state between the phases of skin_animation_system.
struct PosedSkin {
    entt::entity entity = entt::null;
    entt::entity driver = entt::null; // the entity whose Animator drives it
    std::vector<JointPose> pose;
};

} // namespace

void skin_animation_system(entt::registry& registry, float dt, const FootGroundProbe& ground) {
    // In phases, so skins that share joints (one skin per mesh over subsets
    // of a rig, or one skin bound by several meshes) see each other's joints
    // from this tick whatever order the SkinnedMesh pool visits them in:
    //   1. every skin samples its pose and writes its joints' entities,
    //   2. the posed models propagate once,
    //   3. foot placement corrects poses against those fresh transforms,
    //   4. every skin builds its matrices from its joints' live worlds.
    std::vector<PosedSkin> skins;
    std::vector<entt::entity> posed_models; // model roots whose joints moved
    const auto mark = [](std::vector<entt::entity>& models, entt::entity m) {
        if (std::find(models.begin(), models.end(), m) == models.end()) models.push_back(m);
    };

    // A disabled skin (E8.4b) keeps its last pose.
    for (const entt::entity e : registry.view<SkinnedMesh, Transform>(entt::exclude<Disabled>)) {
        const SkinnedMesh& skinned = registry.get<SkinnedMesh>(e);
        if (!skinned.skeleton.valid() || !skinned.skeleton.is_loaded()) continue;
        const animation::SkeletonAsset& skeleton = *skinned.skeleton;
        if (skeleton.joints.empty()) continue;
        AnimationRuntime& rt = registry.get_or_emplace<AnimationRuntime>(e);
        if (rt.last_pose.size() != skeleton.joints.size()) rt = AnimationRuntime{};
        if (!joints_bound(registry, skeleton, rt)) bind_joints(registry, e, skeleton, rt);

        const entt::entity driver = driver_of(registry, e);
        const Animator* anim = driver != entt::null ? &registry.get<Animator>(driver) : nullptr;
        PosedSkin& skin = skins.emplace_back();
        skin.entity = e;
        skin.driver = driver;
        skin.pose = skin_pose(skeleton, anim, rt, dt);
        if (rt.model_root == entt::null) continue;
        write_joint_locals(registry, rt, skin.pose);
        mark(posed_models, rt.model_root);
    }
    for (const entt::entity m : posed_models) propagate_transforms(registry, m);

    std::vector<entt::entity> corrected_models;
    std::vector<glm::mat4> offsets;
    for (PosedSkin& skin : skins) {
        auto& rt = registry.get<AnimationRuntime>(skin.entity);
        const auto* fik = registry.try_get<FootIK>(skin.entity);
        if (fik == nullptr && skin.driver != entt::null) fik = registry.try_get<FootIK>(skin.driver);
        if (skin.driver == entt::null || fik == nullptr || !fik->enabled) {
            rt.feet = {};
            continue;
        }
        const glm::mat4 root = skin_root(registry, skin.entity);
        const bool bound = rt.model_root != entt::null;
        offsets.clear();
        if (bound) {
            // A zero-scale model (a pop-in, or hidden by scale) has no frame
            // to place feet in: skip, and keep no state from it.
            if (!invertible(root)) {
                rt.feet = {};
                continue;
            }
            live_offsets(registry, *registry.get<SkinnedMesh>(skin.entity).skeleton, rt, root,
                         offsets);
        }
        place_feet(registry, skin.entity, *fik, *registry.get<SkinnedMesh>(skin.entity).skeleton,
                   skin.pose, root, offsets, rt, ground, dt);
        if (!bound) continue;
        write_joint_locals(registry, rt, skin.pose);
        mark(corrected_models, rt.model_root);
    }
    for (const entt::entity m : corrected_models) propagate_transforms(registry, m);

    for (const PosedSkin& skin : skins) {
        auto& skinned = registry.get<SkinnedMesh>(skin.entity);
        const auto& rt = registry.get<AnimationRuntime>(skin.entity);
        skinning_matrices(registry, *skinned.skeleton, rt, skin.pose,
                          skin_root(registry, skin.entity), offsets, skinned.joint_matrices);
    }
}

void animation_system(entt::registry& registry, float dt, const FootGroundProbe& ground) {
    node_animation_system(registry, dt);
    transform_system(registry);
    skin_animation_system(registry, dt, ground);
}

} // namespace engine::scene
