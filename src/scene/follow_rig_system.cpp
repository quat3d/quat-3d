// follow_rig_system (G15.2): input, solve, hook, collision and placement per
// follow rig, and the physics cast it uses — see
// include/engine/scene/follow_rig.hpp and docs/follow-rig.md.

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/input/actions.hpp"
#include "engine/physics/physics_world.hpp"
#include "engine/renderer/physical_camera.hpp"
#include "engine/scene/follow_rig.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace engine::scene {

namespace {

// Deep hierarchies are not followed further (cycles are refused by the
// scene, this only bounds the walk and the cast's owner list).
constexpr std::size_t k_max_ignored = follow_max_ignored;

[[nodiscard]] float action_x(const input::Actions& actions, const std::string& name) {
    if (name.empty()) return 0.0F;
    const input::ActionState* s = actions.state(name);
    return s != nullptr && std::isfinite(s->value.x) ? s->value.x : 0.0F;
}

// The entity and its descendants (the bodies the camera never collides with).
void collect_subtree(const entt::registry& r, entt::entity root, std::vector<entt::entity>& out) {
    const std::size_t first = out.size();
    out.push_back(root);
    for (std::size_t i = first; i < out.size() && out.size() < k_max_ignored; ++i) {
        const auto* kids = r.try_get<Children>(out[i]);
        if (kids == nullptr) continue;
        for (const entt::entity c : kids->entities) {
            if (r.valid(c) && std::find(out.begin(), out.end(), c) == out.end()) out.push_back(c);
            if (out.size() >= k_max_ignored) break;
        }
    }
}

// Writes the camera's world pose and carries it to its children.
void place(entt::registry& r, entt::entity e, const glm::mat4& world) {
    set_world_transform(r, e, world);
    thread_local std::vector<entt::entity> stack;
    stack.assign(1, e);
    std::size_t visited = 0;
    while (!stack.empty() && visited++ < k_max_ignored) {
        const entt::entity p = stack.back();
        stack.pop_back();
        const auto* kids = r.try_get<Children>(p);
        if (kids == nullptr) continue;
        const glm::mat4 parent_world = r.get<Transform>(p).world;
        for (const entt::entity c : kids->entities) {
            auto* t = r.valid(c) ? r.try_get<Transform>(c) : nullptr;
            if (t == nullptr) continue;
            t->world = parent_world * t->local;
            stack.push_back(c);
        }
    }
}

} // namespace

void follow_rig_apply_input(FollowRig& rig, const FollowRigInput& in, const input::Actions& actions,
                            float dt) {
    const float pitch_sign = in.invert_pitch ? -1.0F : 1.0F;
    rig.yaw_deg += action_x(actions, in.orbit) * in.orbit_speed_deg * dt +
                   action_x(actions, in.orbit_delta) * in.orbit_delta_deg;
    // Mouse y grows downward: moving the mouse down looks down.
    rig.pitch_deg += pitch_sign * (action_x(actions, in.pitch) * in.pitch_speed_deg * dt -
                                   action_x(actions, in.pitch_delta) * in.orbit_delta_deg);
    if (const float steps = action_x(actions, in.zoom); steps != 0.0F) {
        rig.distance *= std::pow(std::max(in.zoom_step, 1.0001F), -steps);
    }
    follow_rig_clamp(rig);
}

entt::entity follow_rig_target(const entt::registry& registry, FollowRig& rig) {
    if (rig.target != entt::null && registry.valid(rig.target)) return rig.target;
    rig.target = entt::null;
    if (rig.target_name.empty()) return entt::null;
    entt::entity found = entt::null;
    for (auto [e, name] : registry.view<const Name>().each()) {
        if (name.value != rig.target_name) continue;
        if (found != entt::null) return entt::null; // ambiguous: wait until it is unique
        found = e;
    }
    rig.target = found;
    return found;
}

void follow_rig_system(entt::registry& registry, float dt, const FollowEnvironment& env) {
    if (!(dt >= 0.0F) || !std::isfinite(dt)) dt = 0.0F;
    // The hook runs scripts, which may add, remove or replace components:
    // iterate a copy of the rig list and look each rig up again after it.
    // Scratch reused across frames: the system allocates nothing per frame
    // once the lists have grown (main thread only; thread_local keeps tests
    // on other threads independent).
    thread_local std::vector<entt::entity> rigs;
    thread_local std::vector<entt::entity> ignore;
    const auto view = registry.view<FollowRig, Transform>();
    rigs.assign(view.begin(), view.end());
    for (const entt::entity e : rigs) {
        if (!registry.valid(e) || !registry.all_of<FollowRig, Transform>(e)) continue;
        const entt::entity target = follow_rig_target(registry, registry.get<FollowRig>(e));
        if (target == entt::null || target == e || !registry.all_of<Transform>(target)) continue;
        const FollowTarget t = follow_target_of(registry.get<Transform>(target).world);

        FollowPose pose;
        {
            FollowRig& rig = registry.get<FollowRig>(e);
            if (const auto* in = registry.try_get<FollowRigInput>(e); in != nullptr && env.actions != nullptr) {
                follow_rig_apply_input(rig, *in, *env.actions, dt);
            }
            follow_rig_step(rig, t, dt);
            pose = follow_rig_pose(rig);
        }
        if (env.hook) {
            env.hook(e, dt, pose);
            if (!registry.valid(e) || !registry.all_of<FollowRig, Transform>(e)) continue;
        }
        FollowRig& rig = registry.get<FollowRig>(e);

        // The closure captures one pointer, so std::function stores it inline
        // (no allocation on any standard library).
        struct CastContext {
            const FollowEnvironment*       env;
            std::span<const entt::entity> skip;
        } ctx{&env, {}};
        FollowCastFn cast;
        if (env.cast && rig.collision) {
            ignore.clear();
            ignore.push_back(e);
            collect_subtree(registry, target, ignore);
            ctx.skip = ignore;
            cast = [c = &ctx](const glm::vec3& from, const glm::vec3& to, float radius) {
                return c->env->cast(from, to, radius, c->skip);
            };
        }
        const FollowView v = follow_rig_resolve(rig, follow_pivot_goal(rig, t), pose, cast, dt);
        place(registry, e, follow_view_matrix(v));
        // Depth of field (R20) focuses on what the camera looks at.
        if (auto* cam = registry.try_get<Camera>(e); cam != nullptr && rig.focus_lens) {
            cam->lens.focus_distance_m =
                std::clamp(glm::length(v.aim - v.eye), renderer::PhysicalCameraLimits::min_focus_m,
                           renderer::PhysicalCameraLimits::max_focus_m);
        }
    }
}

std::function<std::optional<float>(const glm::vec3& from, const glm::vec3& to, float radius,
                                   std::span<const entt::entity> ignore)>
follow_physics_cast(const physics::PhysicsWorld& world) {
    return [&world](const glm::vec3& from, const glm::vec3& to, float radius,
                    std::span<const entt::entity> ignore) -> std::optional<float> {
        const float length = glm::length(to - from);
        if (!(length > 0.0F) || !std::isfinite(length)) return std::nullopt;
        // The bodies' owners are entity ids: the camera's and the target's
        // hierarchy are skipped inside the query (no per-frame allocation).
        std::array<std::uint32_t, k_max_ignored> owners{};
        // follow_rig_system never passes more (collect_subtree stops there);
        // another caller past the limit would have the excess not ignored.
        assert(ignore.size() <= owners.size() && "follow_physics_cast: ignore list exceeds follow_max_ignored");
        const std::size_t n = std::min(ignore.size(), owners.size());
        for (std::size_t i = 0; i < n; ++i) owners[i] = static_cast<std::uint32_t>(entt::to_integral(ignore[i]));
        physics::PhysicsWorld::ShapeDesc sphere;
        sphere.type = physics::PhysicsWorld::QueryShape::sphere;
        sphere.radius = std::max(radius, 1.0e-3F);
        constexpr physics::LayerMask layers =
            physics::layer_bit(physics::Layer::static_body) | physics::layer_bit(physics::Layer::dynamic);
        const auto hit = world.cast_shape_first(sphere, from, to, glm::quat(1.0F, 0.0F, 0.0F, 0.0F), layers,
                                                std::span<const std::uint32_t>(owners.data(), n));
        if (!hit) return std::nullopt;
        return std::clamp(hit->fraction, 0.0F, 1.0F) * length;
    };
}

} // namespace engine::scene
