// Skeleton pose readback — see engine/scene/skeleton_pose.hpp.

#include "engine/scene/skeleton_pose.hpp"

#include <unordered_set>

#include <entt/entity/registry.hpp>

#include "engine/animation/skeleton.hpp"
#include "engine/scene/components.hpp"

namespace engine::scene {

namespace {

[[nodiscard]] const animation::SkeletonAsset* skeleton_of(const entt::registry& r, entt::entity e) {
    const auto* sm = r.try_get<SkinnedMesh>(e);
    if (sm == nullptr || !sm->skeleton.valid() || !sm->skeleton.is_loaded()) return nullptr;
    return &*sm->skeleton;
}

} // namespace

std::vector<entt::entity> skinned_meshes_under(const entt::registry& r, entt::entity root) {
    std::vector<entt::entity> out;
    std::unordered_set<entt::entity> seen;
    std::vector<entt::entity> stack{root};
    while (!stack.empty()) {
        const entt::entity e = stack.back();
        stack.pop_back();
        if (!r.valid(e) || !seen.insert(e).second) continue;
        if (skeleton_of(r, e) != nullptr) out.push_back(e);
        if (const auto* kids = r.try_get<Children>(e)) {
            for (auto it = kids->entities.rbegin(); it != kids->entities.rend(); ++it) stack.push_back(*it);
        }
    }
    return out;
}

std::vector<glm::mat4> skeleton_pose(const entt::registry& r, entt::entity skinned, PoseSpace space) {
    const animation::SkeletonAsset* skeleton = skeleton_of(r, skinned);
    if (skeleton == nullptr) return {};
    const SkinnedMesh& sm = r.get<SkinnedMesh>(skinned);
    if (sm.joint_matrices.size() != skeleton->joints.size()) return {};
    std::vector<glm::mat4> world(skeleton->joints.size());
    for (std::size_t i = 0; i < world.size(); ++i) {
        world[i] = sm.joint_matrices[i] * glm::inverse(skeleton->joints[i].inverse_bind);
    }
    if (space == PoseSpace::world) return world;
    // A root joint's frame is the model's glTF scene in the world (the skin's
    // Transform.world times its load-time offset, as the animation system
    // poses it): armature nodes above the root joint stay in its transform.
    const auto* t = r.try_get<Transform>(skinned);
    const glm::mat4 scene_frame = (t != nullptr ? t->world : glm::mat4(1.0F)) * sm.root_transform;
    std::vector<glm::mat4> local(world.size());
    for (std::size_t i = 0; i < world.size(); ++i) {
        const int parent = skeleton->joints[i].parent;
        const glm::mat4& frame = parent >= 0 && static_cast<std::size_t>(parent) < world.size()
                                     ? world[static_cast<std::size_t>(parent)]
                                     : scene_frame;
        local[i] = glm::inverse(frame) * world[i];
    }
    return local;
}

std::optional<std::size_t> find_joint(const entt::registry& r, entt::entity skinned,
                                      std::string_view name) {
    const animation::SkeletonAsset* skeleton = skeleton_of(r, skinned);
    if (skeleton == nullptr) return std::nullopt;
    for (std::size_t i = 0; i < skeleton->joints.size(); ++i) {
        if (skeleton->joints[i].name == name) return i;
    }
    return std::nullopt;
}

} // namespace engine::scene
