#include "app/fly_camera.hpp"

#include <cmath>
#include <cstddef>
#include <optional>

#include <glm/gtc/matrix_transform.hpp>

#include "engine/asset/mesh_asset.hpp"
#include "engine/input/device_state.hpp"
#include "engine/scene/bounds.hpp"
#include "engine/scene/camera_framing.hpp"
#include "engine/scene/components.hpp"

namespace quat::app {
namespace {

const glm::vec3 k_world_up(0.0F, 1.0F, 0.0F);

// World-space bounds of everything that draws (engine/scene/bounds.hpp:
// meshes, skinned meshes through their armature, unresolved primitives,
// instanced placements), minus `exclude`. nullopt when nothing draws. Tick the
// scene first so world transforms are current.
std::optional<engine::asset::Aabb> framing_bounds(const engine::scene::Scene& scene,
                                                  entt::entity exclude) {
    const entt::registry& r = scene.registry();
    engine::asset::Aabb box = engine::scene::empty_bounds();
    for (const auto [e, t] : r.view<const engine::scene::Transform>().each()) {
        if (e == exclude) continue;
        if (const auto local = engine::scene::local_draw_bounds(r, e)) {
            engine::scene::merge_bounds(box, engine::scene::transform_bounds(*local, t.world));
        }
    }
    if (engine::scene::bounds_empty(box)) return std::nullopt;
    return box;
}

// The opening view's heading and pitch: from the front-right (+Z, +X) of the
// content, looking down 25 degrees.
const float k_frame_yaw = std::atan2(-1.0F, -0.5F);
const float k_frame_pitch = glm::radians(-25.0F);
constexpr float k_frame_margin = 0.1F;

// Movement keys as USB HID usage ids, which is how DeviceState indexes keys
// (equal to SDL3 scancodes, e.g. SDL_SCANCODE_W == 26).
namespace key {
constexpr std::size_t a = 4;
constexpr std::size_t d = 7;
constexpr std::size_t e = 8;
constexpr std::size_t q = 20;
constexpr std::size_t s = 22;
constexpr std::size_t w = 26;
constexpr std::size_t page_up = 75;
constexpr std::size_t page_down = 78;
constexpr std::size_t right = 79;
constexpr std::size_t left = 80;
constexpr std::size_t down = 81;
constexpr std::size_t up = 82;
constexpr std::size_t left_shift = 225;
} // namespace key

// One movement axis from a key pair: +1, -1 or 0 (both or neither held).
float axis(const engine::input::DeviceState& device, bool ok, std::size_t pos, std::size_t neg) {
    if (!ok) return 0.0F;
    return (device.keys.test(pos) ? 1.0F : 0.0F) - (device.keys.test(neg) ? 1.0F : 0.0F);
}

// World pose of a camera looking from `pos` along `fwd`.
glm::mat4 look_pose(const glm::vec3& pos, const glm::vec3& fwd) {
    return glm::inverse(glm::lookAt(pos, pos + fwd, k_world_up));
}

} // namespace

FlyInputGate editor_fly_gate(bool editor_active, bool text_input, bool looking,
                             bool character_mode, bool viewport_hovered) {
    const bool typing = text_input && !looking;
    FlyInputGate gate;
    gate.wasd = !typing && (!editor_active || looking || character_mode);
    gate.arrows = !typing && (!editor_active || looking || viewport_hovered);
    return gate;
}

bool editor_camera_accepts_clicks(bool editor_active, bool looking, bool viewport_hovered) {
    return !editor_active || looking || viewport_hovered;
}

bool editor_keyboard_captured(bool text_input, bool looking) {
    return text_input && !looking;
}

FlyAxes fly_axes(const engine::input::DeviceState& device, FlyInputGate gate) {
    FlyAxes out;
    out.forward = axis(device, gate.wasd, key::w, key::s) + axis(device, gate.arrows, key::up, key::down);
    out.right = axis(device, gate.wasd, key::d, key::a) + axis(device, gate.arrows, key::right, key::left);
    out.up = axis(device, gate.wasd, key::e, key::q) +
             axis(device, gate.arrows, key::page_up, key::page_down);
    out.fast = device.keys.test(key::left_shift);
    return out;
}

FlyCamera FlyCamera::create(engine::scene::Scene& scene, const Start& start) {
    FlyCamera cam;
    const engine::scene::Camera default_camera{};
    cam.fov_y = default_camera.fov_y;

    // An authored camera: start where it looks from.
    scene.tick(); // world transforms of the loaded scene
    if (const entt::entity authored = engine::scene::find_active_camera(scene.registry());
        authored != entt::null) {
        const auto& c = scene.registry().get<engine::scene::Camera>(authored);
        const glm::mat4& world = scene.registry().get<engine::scene::Transform>(authored).world;
        const engine::scene::FlyAngles angles = engine::scene::fly_angles_from_world(world);
        cam.pos = glm::vec3(world[3]);
        cam.yaw = angles.yaw;
        cam.pitch = glm::clamp(angles.pitch, glm::radians(-89.0F), glm::radians(89.0F));
        cam.fov_y = c.fov_y;
        // Clip planes stay derived from the scene each frame (issue #37),
        // like every other view: they cover what the scene contains.
        cam.move_speed_ = 10.0F;
        if (start.editor) return cam; // the editor's own view, starting here
        cam.owner_ = choose_view_owner(scene.registry(), authored, start.policy);
        switch (cam.owner_) {
        case ViewOwner::free_camera:
            cam.camera_entity_ = authored; // driven in world space (it may have a parent)
            break;
        case ViewOwner::game:
            break; // the game moves its camera; fly() only mirrors it
        case ViewOwner::debug_free:
            cam.lens = c.lens; // the same exposure / depth of field as the game's view
            break;
        }
        return cam;
    }
    // Non-editor builds keep a scene camera entity driven by the fly input
    // (camera_system is their only view path). Editor builds own the fly
    // camera as editor state instead — scene Camera entities are the user's.
    if (!start.editor) {
        cam.camera_entity_ = scene.create_entity("camera");
        scene.registry().emplace<engine::scene::Camera>(cam.camera_entity_);
    }
    if (start.physics_mode) {
        // The physics demo's huge floor would push the framing far away; use
        // a fixed view of the drop zone instead.
        const glm::vec3 eye(8.0F, 5.0F, 10.0F);
        const glm::vec3 fwd = glm::normalize(glm::vec3(0.0F, 1.5F, 0.0F) - eye);
        cam.pos = eye;
        cam.yaw = std::atan2(fwd.z, fwd.x);
        cam.pitch = std::asin(glm::clamp(fwd.y, -0.999F, 0.999F));
        cam.move_speed_ = 6.0F;
        return cam;
    }

    const std::optional<engine::asset::Aabb> bounds = framing_bounds(scene, start.exclude);
    const bool has_geo = bounds.has_value();
    // Nothing to frame: look at the origin.
    const glm::vec3 bmin = has_geo ? bounds->min : glm::vec3(-1.0F);
    const glm::vec3 bmax = has_geo ? bounds->max : glm::vec3(1.0F);
    engine::scene::FramingParams framing;
    framing.yaw = k_frame_yaw;
    framing.pitch = k_frame_pitch;
    framing.fov_y = default_camera.fov_y;
    framing.aspect = start.aspect;
    framing.margin = k_frame_margin;
    framing.near_z = default_camera.near_z;
    cam.pos = engine::scene::frame_box(bmin, bmax, framing);
    cam.yaw = k_frame_yaw;
    cam.pitch = k_frame_pitch;
    cam.move_speed_ = has_geo ? glm::max(1.0F, 0.5F * glm::length(bmax - bmin)) : 3.0F;
    return cam;
}

void FlyCamera::begin_input() {
    look_dx_ = 0.0F;
    look_dy_ = 0.0F;
}

void FlyCamera::apply_look() {
    constexpr float look_sensitivity = 0.0025F;
    yaw += look_dx_ * look_sensitivity;
    pitch = glm::clamp(pitch - look_dy_ * look_sensitivity, glm::radians(-89.0F),
                       glm::radians(89.0F));
}

glm::vec3 FlyCamera::character_wish(const FlyAxes& axes) const {
    if (owner_ == ViewOwner::game) return glm::vec3(0.0F);
    // WASD drives the character along the camera's heading (third-person).
    const glm::vec3 fwd_h = glm::normalize(glm::vec3(std::cos(yaw), 0.0F, std::sin(yaw)));
    const glm::vec3 right_h = glm::normalize(glm::cross(fwd_h, k_world_up));
    const glm::vec3 wish = fwd_h * axes.forward + right_h * axes.right;
    return wish != glm::vec3(0.0F) ? glm::normalize(wish) : glm::vec3(0.0F);
}

void FlyCamera::fly(engine::scene::Scene& scene, const FlyAxes& axes, float dt) {
    entt::registry& r = scene.registry();
    if (owner_ == ViewOwner::game) {
        // The game moves its camera; report where it is, never move it. The
        // active one each frame: a game may switch cameras (a cutscene).
        const entt::entity active = engine::scene::find_active_camera(r);
        if (active != entt::null) {
            const glm::mat4& world = r.get<engine::scene::Transform>(active).world;
            const engine::scene::FlyAngles angles = engine::scene::fly_angles_from_world(world);
            pos = glm::vec3(world[3]);
            yaw = angles.yaw;
            pitch = glm::clamp(angles.pitch, glm::radians(-89.0F), glm::radians(89.0F));
        }
        return;
    }
    // Free-fly camera: right-drag looks, WASD moves, Q/E down/up, Shift fast.
    const glm::vec3 cam_fwd = forward();
    const glm::vec3 cam_right = glm::normalize(glm::cross(cam_fwd, k_world_up));
    const glm::vec3 move = cam_fwd * axes.forward + cam_right * axes.right + k_world_up * axes.up;
    const float speed = move_speed_ * speed_scale * (axes.fast ? 4.0F : 1.0F);
    if (move != glm::vec3(0.0F)) {
        pos += glm::normalize(move) * speed * dt;
    }
    // valid: the editor can delete any entity, including the camera.
    // set_world_transform: an authored camera may hang under a parent.
    if (r.valid(camera_entity_)) {
        engine::scene::set_world_transform(r, camera_entity_, look_pose(pos, cam_fwd));
    }
}

void FlyCamera::follow(engine::scene::Scene& scene, entt::entity target_entity) {
    // Third-person follow camera, placed after the character has moved.
    // try_get: the editor can delete the character entity.
    if (owner_ == ViewOwner::game || !scene.registry().valid(target_entity)) return;
    const auto* char_tf = scene.registry().try_get<engine::scene::Transform>(target_entity);
    if (char_tf == nullptr) return;
    const glm::vec3 target = glm::vec3(char_tf->world[3]) + glm::vec3(0.0F, 0.8F, 0.0F);
    pos = target - forward() * 5.0F;
    if (scene.registry().valid(camera_entity_)) {
        engine::scene::set_world_transform(scene.registry(), camera_entity_,
                                           glm::inverse(glm::lookAt(pos, target, k_world_up)));
    }
}

engine::scene::ClipRange FlyCamera::clip() const {
    return engine::scene::apply_clip_overrides(auto_clip_, near_override, far_override);
}

void FlyCamera::set_derived_clip(engine::scene::Scene& scene,
                                 const engine::scene::ClipRange& derived) {
    auto_clip_ = derived;
    // Without the editor the view renders through the driven entity.
    entt::registry& r = scene.registry();
    if (auto* c = r.valid(camera_entity_) ? r.try_get<engine::scene::Camera>(camera_entity_)
                                          : nullptr) {
        const engine::scene::ClipRange planes = clip();
        c->near_z = planes.near_z;
        c->far_z = planes.far_z;
    }
}

glm::vec3 FlyCamera::forward() const {
    return glm::vec3(std::cos(pitch) * std::cos(yaw), std::sin(pitch),
                     std::cos(pitch) * std::sin(yaw));
}

// View/projection for the free-fly camera. In editor builds the fly camera is
// editor state (per CLAUDE.md it never lives in the ECS): scene Camera entities
// belong to the user's scene, keep their authored transforms, and take over the
// view only in play mode. Conventions mirror camera_system (Vulkan Y flip).
engine::scene::CameraMatrices FlyCamera::matrices(float aspect) const {
    // R20: a focal length on the lens sets the field of view.
    return view_matrices(pos, yaw, pitch, engine::renderer::effective_fov_y(lens, fov_y), clip(),
                         aspect);
}

engine::scene::CameraMatrices view_matrices(const glm::vec3& pos, float yaw, float pitch,
                                            float fov_y, const engine::scene::ClipRange& clip,
                                            float aspect) {
    const glm::vec3 fwd(std::cos(pitch) * std::cos(yaw), std::sin(pitch),
                        std::cos(pitch) * std::sin(yaw));
    engine::scene::CameraMatrices out;
    out.position = pos;
    out.view = glm::lookAt(pos, pos + fwd, k_world_up);
    out.projection = glm::perspective(fov_y, aspect, clip.near_z, clip.far_z);
    out.projection[1][1] *= -1.0F; // Vulkan clip space: Y points down
    out.view_proj = out.projection * out.view;
    return out;
}

} // namespace quat::app
