// editor.* (issue #279): read and set what the human has selected in the
// editor, and optionally frame it in the viewport, so a model and the person
// at the editor can point at the same entity. Editor builds only: the
// application fills WorldServices::editor_selection / editor_select when the
// editor layer exists; elsewhere both methods answer `unavailable`.

#include <string>

#include <nlohmann/json.hpp>

#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] std::unexpected<RpcError> no_editor(std::string_view method) {
    return rpc_fail(rpc_code::unavailable,
                    std::string(method) +
                        ": unavailable in this build — the editor is only in editor builds "
                        "(the `game` executable built with ENGINE_EDITOR), not in quat-player "
                        "or shipping packages");
}

[[nodiscard]] Json selection_json(const entt::registry& r, entt::entity e) {
    if (e == entt::null || !r.valid(e)) return Json{{"entity", nullptr}};
    const auto* name = r.try_get<scene::Name>(e);
    return Json{{"entity", entity_json(e)}, {"name", name != nullptr ? name->value : std::string()}};
}

RpcResult selection_get(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!ctx.services.editor_selection) return no_editor("editor.selection.get");
    return selection_json(ctx.scene->registry(), ctx.services.editor_selection());
}

// {entity: id | name | null, frame?=false} -> {entity, name?, camera?}.
RpcResult select(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    const Json* ref = f.raw("entity");
    bool frame = false;
    f.boolean("frame", frame);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (ref == nullptr) {
        return bad_params("entity: required (an entity id or unique name, or null to deselect)");
    }
    auto e = resolve_parent(r, *ref, "entity"); // null -> entt::null (deselect)
    if (!e) return std::unexpected(e.error());
    if (*e == entt::null && frame) return bad_params("frame: needs an entity to frame (entity is null)");
    if (!ctx.services.editor_select) return no_editor("editor.select");

    // Frame first, so a camera failure leaves the selection unchanged.
    Json camera;
    if (frame) {
        auto framed = ctx.server->call("camera.frame", Json{{"entity", entity_json(*e)}});
        if (!framed) return std::unexpected(framed.error());
        camera = std::move(*framed);
    }
    ctx.services.editor_select(*e);
    Json out = selection_json(r, *e);
    if (frame) out["camera"] = std::move(camera);
    return out;
}

} // namespace

void register_editor_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("editor.selection.get",
                      "The entity selected in the editor: {} -> {entity: id | null, name?}. "
                      "Editor builds only.",
                      [ctx](const Json& p) { return selection_get(*ctx, p); });
    server.add_method("editor.select",
                      "Select an entity in the editor (null deselects), optionally framing it in "
                      "the viewport: {entity, frame?=false} -> {entity, name?, camera?}. Editor "
                      "builds only.",
                      [ctx](const Json& p) { return select(*ctx, p); });
}

} // namespace engine::remote::world
