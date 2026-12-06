// render.pick — what the view shows at a viewport point (ROADMAP A14.1,
// issue #333): the entity, the world point and the surface normal, from the
// application's GPU pick pass (engine/renderer/pick.hpp). Deferred: the reply
// comes once the next frame's readback lands.

#include <memory>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] Json pick_json(const entt::registry& r, const PickResult& p) {
    if (!p.hit) return Json{{"hit", false}};
    entt::entity e = entt::null;
    std::string kind = "mesh";
    if (p.terrain) {
        kind = "terrain";
        if (const auto terrain = find_terrain(r)) e = terrain->entity;
    } else if (p.object != 0xFFFFFFFFU) {
        const auto candidate = static_cast<entt::entity>(p.object);
        if (r.valid(candidate)) e = candidate;
        if (p.instanced) kind = "instance";
        if (p.biome) kind = "biome";
    }
    Json out = {{"hit", true},
                {"kind", kind},
                {"entity", e == entt::null ? Json(nullptr) : entity_json(e)},
                {"point", vec3_json(p.point)},
                {"normal", vec3_json(p.normal)},
                {"distance", p.distance}};
    if (e != entt::null) {
        const auto* name = r.try_get<scene::Name>(e);
        out["name"] = name != nullptr ? name->value : std::string();
    }
    if (p.instanced) out["instance"] = p.element;
    if (p.biome) {
        out["biome"] = Json{{"recipe", p.biome->recipe},
                            {"recipe_name", p.biome->name},
                            {"block", Json::array({p.biome->block.x, p.biome->block.y})},
                            {"placement", p.biome->placement},
                            {"part", p.biome->part}};
    }
    return out;
}

void render_pick(const ContextPtr& ctx, const Json& params, Responder responder) {
    core::JsonFields f(params, "");
    PickRequest request;
    if (!f.has("x")) f.fail("x", "required (0 = left edge of the view, 1 = right)");
    if (!f.has("y")) f.fail("y", "required (0 = top edge of the view, 1 = bottom)");
    f.number("x", request.x, 0.0F, 1.0F).number("y", request.y, 0.0F, 1.0F);
    if (auto ok = finish(f); !ok) {
        responder.reply(std::unexpected(ok.error()));
        return;
    }
    if (!ctx->services.pick) {
        responder.reply(unavailable("rendering (render.pick needs the renderer)"));
        return;
    }
    // The reply callback is a std::function (copyable); the move-only
    // responder rides in a shared_ptr.
    auto shared = std::make_shared<Responder>(std::move(responder));
    ctx->services.pick(request, [ctx, shared](std::expected<PickResult, core::Error> result) {
        if (!shared->pending()) return;
        if (!result) {
            shared->reply(rpc_fail(rpc_code::failed, result.error().message));
            return;
        }
        shared->reply(pick_json(ctx->scene->registry(), *result));
    });
}

} // namespace

void register_render_pick_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_deferred_method(
        "render.pick",
        "What the view shows at a viewport point: {x, y} in [0, 1] (origin top-left) -> {hit, "
        "kind: mesh|instance|biome|terrain, entity, name, instance?, biome?: {recipe, recipe_name, "
        "block: [x, z], placement, part}, point, normal, distance}, from the next rendered frame "
        "(pixel-exact, alpha-tested).",
        [ctx](const Json& p, Responder r) { render_pick(ctx, p, std::move(r)); });
}

} // namespace engine::remote::world
