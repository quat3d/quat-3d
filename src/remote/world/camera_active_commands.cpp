// camera.active.* (ROADMAP G15.2): the game camera — which camera is the
// scene's active one, and whether the view looks through it (the editor's
// "Game camera" box during Play), so render.screenshot shows what the player
// sees (#305). See docs/remote-control.md.

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] Json active_json(const Context& ctx) {
    const entt::registry& r = ctx.scene->registry();
    const entt::entity cam = scene::find_active_camera(r);
    Json out = Json::object();
    out["entity"] = cam == entt::null ? Json(nullptr) : entity_json(cam);
    const auto* name = cam == entt::null ? nullptr : r.try_get<scene::Name>(cam);
    out["name"] = name != nullptr ? Json(name->value) : Json(nullptr);
    const GameCameraState state = ctx.services.game_camera_state ? ctx.services.game_camera_state()
                                                                 : GameCameraState{.view = true, .viewing = false};
    out["view"] = state.view;
    out["viewing"] = state.viewing;
    out["playing"] = ctx.services.playing ? ctx.services.playing() : true;
    return out;
}

RpcResult active_get(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    return active_json(ctx);
}

// {entity?, view?}: make `entity` the active camera; turn the editor's Game
// camera view on or off.
RpcResult active_set(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    const Json* ref = f.raw("entity");
    std::optional<bool> view;
    if (const Json* v = f.raw("view"); v != nullptr && !v->is_null()) {
        if (!v->is_boolean()) return bad_params("view: expected true or false");
        view = v->get<bool>();
    }
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    entt::registry& r = ctx.scene->registry();
    std::optional<entt::entity> camera;
    if (ref != nullptr && !ref->is_null()) {
        auto e = resolve_entity(r, *ref, "entity");
        if (!e) return std::unexpected(e.error());
        camera = *e;
    }
    if (!camera && !view) return bad_params("pass entity (the camera to make active) and/or view (true or false)");
    if (ctx.services.choose_game_camera) {
        if (auto ok = ctx.services.choose_game_camera(camera, view); !ok) return bad_params(ok.error().message);
    } else {
        if (view) return unavailable("the game camera view (no editor)");
        if (auto ok = scene::set_active_camera(r, *camera); !ok) return bad_params("entity: " + ok.error().message);
    }
    return active_json(ctx);
}

} // namespace

void register_camera_active_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("camera.active.get",
                      "The game camera: {} -> {entity|null, name, view (the editor's Game camera box), viewing "
                      "(the view renders through it now), playing}.",
                      [ctx](const Json& p) { return active_get(*ctx, p); });
    server.add_method("camera.active.set",
                      "Choose the game camera and look through it: {entity? (camera to make active), view? "
                      "(true: the editor's Play view and render.screenshot use it)} -> as camera.active.get.",
                      [ctx](const Json& p) { return active_set(*ctx, p); });
}

} // namespace engine::remote::world
