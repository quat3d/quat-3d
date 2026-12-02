#pragma once

// Animation systems: clip playback with inertialized / crossfaded clip
// switches, node (TRS) animation, foot placement, and skinning matrices
// (Phase 5, G8, #301 / #302).
//
// Each Animator drives one glTF model (or, in older scenes, one skin). A tick
// runs in this order:
//   1. node_animation_system (before transform_system): advance every
//      Animator's clock, then write the channels that target the model's
//      non-joint nodes into their entities' Transform.local.
//   2. transform_system: world transforms, including the animated nodes.
//   3. skin_animation_system, in phases so skins sharing joints all see this
//      tick's pose: every skin samples its joints' pose (applying any running
//      transition) and writes its joints' entities' Transform.local; the
//      posed models propagate; FootIK corrects poses against those
//      transforms (and propagates again); then every skin's
//      SkinnedMesh::joint_matrices = joint world * inverse bind. Rigid parts
//      parented under bones follow them in the same tick.

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/animation/animator.hpp"
#include "engine/animation/foot_placement.hpp"
#include "engine/animation/inertialization.hpp"
#include "engine/asset/asset_manager.hpp"

namespace engine::scene {

// Ground under a foot: cast straight down from `origin` for `length` metres,
// skipping colliders owned by `ignore` (the character's whole hierarchy:
// its body or controller entity and everything parented under it).
using FootGroundProbe = std::function<std::optional<animation::GroundHit>(
    const glm::vec3& origin, float length, std::span<const entt::entity> ignore)>;

// System-managed per-entity animation state (not serialized; recreated on
// demand). Holds the pose history inertialization starts from, a running
// crossfade, and the resolved foot rig with its smoothed offsets. On a
// skinned entity it covers the skin's joints; on a model root (as part of
// ModelAnimationRuntime) the model's animated non-joint nodes.
struct AnimationRuntime {
    std::vector<animation::JointPose> last_pose; // previous tick's pose (before FootIK)
    std::vector<animation::JointPose> prev_pose; // the one before it
    float                             last_dt = 0.0F;
    animation::Inertializer           inertializer;

    asset::AssetHandle<animation::AnimClipAsset> playing; // clip of the last tick
    float                                        playing_time = 0.0F;
    asset::AssetHandle<animation::AnimClipAsset> fade_from; // crossfade source
    float                                        fade_time = 0.0F;
    float                                        fade_elapsed = 0.0F;
    float                                        fade_duration = 0.0F;

    animation::FootRig                foot_rig;
    const animation::SkeletonAsset*   foot_rig_skeleton = nullptr;
    std::string                       foot_rig_names; // pelvis|left|right it resolved
    animation::FootPlacementState     feet;
    animation::FootPlacementResult    foot_result;
    std::vector<entt::entity>         probe_ignore; // reused buffer for the probes

    // A skin's joints bound to the entities of their glTF nodes (ModelNode),
    // one per joint (entt::null where none is found). Empty when the skin is
    // not part of a spawned model (then its skeleton's stored hierarchy is
    // used). Rebuilt whenever an entity goes away or changes.
    const animation::SkeletonAsset* bound_skeleton = nullptr;
    std::vector<entt::entity>       joint_entities;
    entt::entity                    model_root = entt::null;
};

// On an Animator entity that roots a spawned model: the pose state of the
// model's animated non-joint nodes, and which entities they are.
// A mesh node whose morph weights the clips animate: its `count` weights
// ride in the pose after the nodes' transforms, from entry `first`, one per
// entry in JointPose::translation.x, so clip transitions blend them like
// any transform. `entities` are its primitives' MorphWeights holders.
struct MorphWeightBinding {
    int                       node = -1;
    std::uint32_t             first = 0;
    std::uint32_t             count = 0;
    std::vector<entt::entity> entities;
};

struct ModelAnimationRuntime {
    AnimationRuntime                  pose;
    std::vector<int>                  nodes;    // glTF nodes, ascending
    std::vector<entt::entity>         entities; // parallel to `nodes`
    std::vector<animation::JointPose> rest;     // parallel to `nodes`, then the weights
    std::vector<MorphWeightBinding>   morphs;   // by node, ascending
    std::vector<float>                weights;  // scratch for sampling one channel
    std::vector<asset::AssetId>       clip_ids; // the clip set `nodes` was gathered from
};

// Step 1 above: advance every Animator by `dt`, then pose the non-joint nodes
// its clips animate. Run before transform_system.
void node_animation_system(entt::registry& registry, float dt);

// Step 3 above: pose every skin from the Animator that drives it (its own, else
// the nearest ancestor's; a skin with none is held in its bind pose), apply
// FootIK with `ground` probing, write its joints' entities and
// SkinnedMesh::joint_matrices. Run after transform_system, with the same `dt`
// as node_animation_system (transitions keep their own clocks).
void skin_animation_system(entt::registry& registry, float dt,
                           const FootGroundProbe& ground = {});

// The whole sequence (node animation, transform_system, skins) for callers
// that tick animation on its own.
void animation_system(entt::registry& registry, float dt, const FootGroundProbe& ground = {});

} // namespace engine::scene
