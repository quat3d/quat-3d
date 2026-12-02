#include "app/view_owner.hpp"

#include <entt/entity/registry.hpp>

#include "engine/scene/camera_framing.hpp"
#include "engine/scene/camera_rig.hpp"
#include "engine/scene/follow_rig.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace quat::app {

bool game_controls_camera(const entt::registry& registry, entt::entity camera) {
    if (!registry.valid(camera)) return false;
    if (registry.any_of<engine::scene::Script, engine::scene::CameraRig, engine::scene::FollowRig>(camera)) {
        return true;
    }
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

std::expected<void, engine::core::Error> check_remote_view_control(ViewOwner owner) {
    if (owner != ViewOwner::game) return {};
    return std::unexpected(engine::core::Error{
        "the game owns the view (its camera is moved by a script, a camera rig or a parent, "
        "or the game authored it); set QUAT_FREE_CAMERA=1 or \"debug_free_camera\": true in "
        "game.json to fly the debug camera, or pass a camera to render.screenshot"});
}

void sync_remote_view_to_scene(entt::registry& registry, ViewOwner owner, float fov_y,
                               const engine::renderer::PhysicalCamera& lens) {
    if (owner != ViewOwner::free_camera) return;
    const entt::entity cam = engine::scene::find_active_camera(registry);
    if (cam == entt::null) return;
    auto& c = registry.get<engine::scene::Camera>(cam);
    c.fov_y = fov_y;
    c.lens = lens;
}

std::optional<SceneViewPose> active_camera_view(const entt::registry& registry) {
    const entt::entity cam = engine::scene::find_active_camera(registry);
    if (cam == entt::null) return std::nullopt;
    const auto& c = registry.get<engine::scene::Camera>(cam);
    const glm::mat4& world = registry.get<engine::scene::Transform>(cam).world;
    const engine::scene::FlyAngles angles = engine::scene::fly_angles_from_world(world);
    SceneViewPose out;
    out.position = glm::vec3(world[3]);
    out.yaw = angles.yaw;
    out.pitch = angles.pitch;
    out.fov_y = c.fov_y; // the lens (focal length) may replace it, as for camera.get
    out.near_z = c.near_z;
    out.far_z = c.far_z;
    out.lens = c.lens;
    return out;
}

} // namespace quat::app
