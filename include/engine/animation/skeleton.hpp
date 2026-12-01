#pragma once

// SkeletonAsset — joint hierarchy + bind pose (Phase 5, Slice 5.1).
//
// A glTF skin flattened into a joint array: each joint stores its name, the
// index of its parent joint (-1 for a root), its local bind-pose TRS, and the
// inverse bind matrix that takes a vertex from model space into the joint's
// local space. The animator (5.3) overrides the local TRS per frame and walks
// this hierarchy to produce skinning matrices (joint_world * inverse_bind).

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace engine::animation {

// One joint in the skeleton. `parent` indexes into SkeletonAsset::joints, or is
// -1 for a root. The TRS is the bind-pose local transform (the default used when
// no animation channel drives this joint).
//
// glTF joints need not be direct children of one another, and root joints need
// not share a parent: `parent_offset` holds the fixed transform between the
// joint and its parent joint's frame. For a root joint it is the global
// transform of the joint's parent node in the glTF scene (identity for a scene
// root: an armature node's scale and rotation live here); for any other joint
// it is the product of the local transforms of the non-joint nodes between the
// parent joint and this one (identity when the parent node is the joint).
struct Joint {
    std::string name;
    int         parent = -1; // index into joints, -1 = root
    int         node = -1;    // source glTF node index (maps clip channels here)
    glm::mat4   parent_offset{1.0F}; // parent frame -> this joint's parent node

    glm::vec3 translation{0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; // identity (w, x, y, z)
    glm::vec3 scale{1.0F};

    glm::mat4 inverse_bind{1.0F};
};

struct SkeletonAsset {
    std::vector<Joint> joints;

    [[nodiscard]] bool valid() const noexcept { return !joints.empty(); }
    [[nodiscard]] std::size_t joint_count() const noexcept { return joints.size(); }

    // Local bind-pose matrix for joint `i` (T * R * S).
    [[nodiscard]] glm::mat4 local_bind(std::size_t i) const;
};

// Compose world-space joint matrices from per-joint local matrices, resolving
// parents before children (robust to any joint ordering). `local.size()` must
// equal the joint count. Each joint's world is
//   (parent < 0 ? root_transform : world[parent]) * offset * local
// where `offset` is the joint's `parent_offset`, or `offsets[j]` when
// `offsets` is given (one per joint: the live transforms of the nodes above
// each joint, Joint::parent_offset's meaning). `root_transform` is the world
// transform of the glTF scene the skeleton came from.
[[nodiscard]] std::vector<glm::mat4>
compute_world_matrices(const SkeletonAsset& skeleton, std::span<const glm::mat4> local,
                       const glm::mat4& root_transform = glm::mat4(1.0F),
                       std::span<const glm::mat4> offsets = {});

// World-space joint matrices for the bind pose (every joint at its bind TRS),
// in the glTF scene's frame.
[[nodiscard]] std::vector<glm::mat4> compute_bind_world(const SkeletonAsset& skeleton);

// The frame a joint's local transform is relative to: the parent joint's
// world (or `root_transform` for a root joint) times the joint's parent
// offset (`offsets[joint]` when given).
[[nodiscard]] glm::mat4 joint_parent_frame(const SkeletonAsset& skeleton, std::size_t joint,
                                           std::span<const glm::mat4> world,
                                           const glm::mat4& root_transform,
                                           std::span<const glm::mat4> offsets = {});

} // namespace engine::animation
