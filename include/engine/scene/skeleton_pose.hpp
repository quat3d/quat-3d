#pragma once

// Skeleton pose readback (ROADMAP A14.1, #333): a skinned mesh's joints as
// the animation system last posed them, for the remote animation.pose and
// Lua's e:joint(). One implementation, so both report the same frame.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

namespace engine::scene {

enum class PoseSpace : std::uint8_t {
    world, // world space
    local, // relative to the parent joint; root joints relative to the model (glTF scene) frame
};

// The skinned meshes `root` shows: itself and its descendants that carry a
// loaded skeleton, in subtree pre-order.
[[nodiscard]] std::vector<entt::entity> skinned_meshes_under(const entt::registry& registry,
                                                             entt::entity root);

// The joints' matrices of skinned mesh `skinned` in `space`, indexed like
// its skeleton's joints. Empty when the animation system has not posed it
// yet (its joint_matrices are written each tick), or it is not a skinned
// mesh with a loaded skeleton. World space is joint_matrices * the inverse
// of each inverse bind; local space divides by the parent joint's world or,
// for roots, Transform::world * SkinnedMesh::root_transform (the frame the pose was built in).
[[nodiscard]] std::vector<glm::mat4> skeleton_pose(const entt::registry& registry,
                                                   entt::entity skinned, PoseSpace space);

// Index of the joint named `name` in skinned mesh `skinned`'s skeleton.
[[nodiscard]] std::optional<std::size_t> find_joint(const entt::registry& registry,
                                                    entt::entity skinned, std::string_view name);

} // namespace engine::scene
