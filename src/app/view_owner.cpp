#include "app/view_owner.hpp"

#include <entt/entity/registry.hpp>

#include "engine/scene/camera_rig.hpp"
#include "engine/scene/components.hpp"

namespace quat::app {

bool game_controls_camera(const entt::registry& registry, entt::entity camera) {
    if (!registry.valid(camera)) return false;
    if (registry.any_of<engine::scene::Script, engine::scene::CameraRig>(camera)) return true;
    const auto* parent = registry.try_get<engine::scene::Parent>(camera);
    return parent != nullptr && registry.valid(parent->entity);
}

ViewOwner choose_view_owner(const entt::registry& registry, entt::entity authored,
                            const ViewPolicy& policy) {
    if (authored == entt::null || !registry.valid(authored)) return ViewOwner::free_camera;
    if (policy.debug_free_camera) return ViewOwner::debug_free;
    if (policy.game_project || game_controls_camera(registry, authored)) return ViewOwner::game;
    return ViewOwner::free_camera;
}

} // namespace quat::app
