// camera.follow.* (ROADMAP G15.2): read, attach and drive a third-person
// follow rig. See docs/remote-control.md and docs/follow-rig.md.

#include <string>

#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/follow_rig.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

// The rig named by `entity`, or the active camera's, or the only one.
[[nodiscard]] std::expected<entt::entity, RpcError> follow_entity(const Context& ctx, const Json* ref) {
    const entt::registry& r = ctx.scene->registry();
    if (ref != nullptr && !ref->is_null()) return resolve_entity(r, *ref, "entity");
    entt::entity found = entt::null;
    for (const entt::entity e : r.view<const scene::FollowRig>()) {
        const auto* cam = r.try_get<scene::Camera>(e);
        if (cam != nullptr && cam->is_active) return e;
        if (found == entt::null) found = e;
    }
    if (found == entt::null) {
        return rpc_fail(rpc_code::not_found,
                        "no entity has a follow_rig (attach one: camera.follow.set {entity: <camera>, target: "
                        "<player>})");
    }
    return found;
}

[[nodiscard]] Json follow_json(const Context& ctx, entt::entity e) {
    const entt::registry& r = ctx.scene->registry();
    const std::string only[] = {"follow_rig", "follow_rig_input"};
    scene::EncodeOptions opts;
    opts.only = only;
    Json out = scene::encode_components(r, e, opts);
    out["entity"] = entity_json(e);
    return out;
}

// Cuts the rig to its targets and places the camera there at once (the
// physics world, when one runs, still pulls it in front of walls).
void snap(Context& ctx, entt::entity e) {
    entt::registry& r = ctx.scene->registry();
    auto& rig = r.get<scene::FollowRig>(e);
    const entt::entity target = scene::follow_rig_target(r, rig);
    if (target == entt::null || !r.all_of<scene::Transform>(target) || !r.all_of<scene::Transform>(e)) return;
    const scene::FollowTarget t = scene::follow_target_of(world_matrix(r, target));
    scene::follow_rig_snap(rig, t);
    scene::FollowCastFn cast;
    const physics::PhysicsWorld* world = ctx.services.physics_world ? ctx.services.physics_world() : nullptr;
    std::vector<entt::entity> ignore;
    if (world != nullptr && rig.collision) {
        ignore = subtree(r, target);
        ignore.push_back(e);
        cast = [query = scene::follow_physics_cast(*world), &ignore](const glm::vec3& from, const glm::vec3& to,
                                                                    float radius) {
            return query(from, to, radius, ignore);
        };
    }
    const scene::FollowView view = scene::follow_rig_resolve(rig, scene::follow_pivot_goal(rig, t),
                                                                scene::follow_rig_pose(rig), cast, 0.0F);
    scene::set_world_transform(r, e, scene::follow_view_matrix(view));
    refresh_world(r, e);
}

RpcResult follow_get(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    const Json* ref = f.raw("entity");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto e = follow_entity(ctx, ref);
    if (!e) return std::unexpected(e.error());
    if (!ctx.scene->registry().all_of<scene::FollowRig>(*e)) {
        return rpc_fail(rpc_code::not_found, "entity has no follow_rig");
    }
    return follow_json(ctx, *e);
}

// {entity?, immediate?=false, input?, <follow_rig fields>}: merges the fields
// into the rig (adding one to `entity` if it has none), and `input` into
// follow_rig_input.
RpcResult follow_set(Context& ctx, const Json& params) {
    if (!params.is_object()) return bad_params("expected an object");
    const Json* ref = params.contains("entity") ? &params["entity"] : nullptr;
    bool immediate = false;
    Json fields = params;
    fields.erase("entity");
    if (params.contains("immediate")) {
        if (!params["immediate"].is_boolean()) return bad_params("immediate: expected true or false");
        immediate = params["immediate"].get<bool>();
        fields.erase("immediate");
    }
    Json input;
    if (params.contains("input")) {
        input = params["input"];
        fields.erase("input");
    }
    auto e = follow_entity(ctx, ref);
    if (!e) return std::unexpected(e.error());
    entt::registry& r = ctx.scene->registry();
    if (!r.all_of<scene::Transform>(*e)) return bad_params("entity has no transform");
    if (auto ok = scene::apply_component(r, *e, "follow_rig", fields, true); !ok) {
        return bad_params(ok.error().message);
    }
    if (!input.is_null()) {
        if (auto ok = scene::apply_component(r, *e, "follow_rig_input", input, true); !ok) {
            return bad_params(ok.error().message);
        }
    }
    if (immediate) snap(ctx, *e);
    return follow_json(ctx, *e);
}

} // namespace

void register_camera_follow_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("camera.follow.get",
                      "A third-person follow rig: {entity? (default: the active camera's rig)} -> {entity, "
                      "follow_rig (targets + current pose), follow_rig_input?}.",
                      [ctx](const Json& p) { return follow_get(*ctx, p); });
    server.add_method("camera.follow.set",
                      "Attach or drive a follow rig: {entity?, immediate? (cut), target?, yaw_deg?, pitch_deg?, "
                      "distance?, shoulder_offset?, ...follow_rig fields, input? (follow_rig_input)}.",
                      [ctx](const Json& p) { return follow_set(*ctx, p); });
}

} // namespace engine::remote::world
