// decal.place / decal.edit / decal.remove / decal.query — deferred decals
// (ROADMAP R24.1), through the control surface shared with the Lua `decals`
// table (engine/scene/decal_api.hpp). docs/remote-control.md, "Decals".

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/decal.hpp"
#include "engine/scene/decal_api.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] scene::DecalTextureRoots texture_roots(const Context& ctx) {
    return {ctx.services.project_root ? ctx.services.project_root() : std::filesystem::path{},
            ctx.services.engine_root ? ctx.services.engine_root() : std::filesystem::path{}};
}

[[nodiscard]] Json report(const entt::registry& r, entt::entity e) {
    Json out = scene::decal_report(r, e);
    out["entity"] = entity_json(e);
    return out;
}

// The entity a decal.* call names, and the call's other fields.
struct Target {
    entt::entity entity = entt::null;
    Json         rest = Json::object();
};
[[nodiscard]] std::expected<Target, RpcError> target(const Context& ctx, const Json& params) {
    if (!params.is_object()) return bad_params("expected an object");
    const auto it = params.find("entity");
    if (it == params.end()) return bad_params("entity: required (a decal's id or exact name)");
    auto e = resolve_entity(ctx.scene->registry(), *it, "entity");
    if (!e) return std::unexpected(e.error());
    Target t{*e, params};
    t.rest.erase("entity");
    return t;
}

RpcResult decal_place(Context& ctx, const Json& params) {
    auto e = scene::place_decal(*ctx.scene, params, texture_roots(ctx));
    if (!e) return bad_params(e.error().message);
    return report(ctx.scene->registry(), *e);
}

RpcResult decal_edit(Context& ctx, const Json& params) {
    auto t = target(ctx, params);
    if (!t) return std::unexpected(t.error());
    if (auto ok = scene::edit_decal(*ctx.scene, t->entity, t->rest, texture_roots(ctx)); !ok) {
        return bad_params(ok.error().message);
    }
    return report(ctx.scene->registry(), t->entity);
}

// Removes the decal; the entity goes too when nothing else is left on it
// (only its transform and name, no children), unless keep_entity.
RpcResult decal_remove(Context& ctx, const Json& params) {
    auto t = target(ctx, params);
    if (!t) return std::unexpected(t.error());
    core::JsonFields f(t->rest, "");
    bool keep = false;
    f.boolean("keep_entity", keep);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    entt::registry& r = ctx.scene->registry();
    if (!r.all_of<scene::Decal>(t->entity)) return bad_params("entity: has no decal");
    (void)scene::remove_component(r, t->entity, "decal");
    bool destroyed = false;
    if (!keep) {
        const std::vector<std::string_view> left = scene::component_names(r, t->entity);
        const bool bare = std::all_of(left.begin(), left.end(), [](std::string_view n) {
            return n == "transform" || n == "name";
        });
        const scene::Children* kids = r.try_get<scene::Children>(t->entity);
        if (bare && (kids == nullptr || kids->entities.empty())) {
            (void)ctx.scene->set_parent(t->entity, entt::null);
            r.destroy(t->entity);
            destroyed = true;
        }
    }
    return Json{{"removed", true}, {"destroyed", destroyed}};
}

RpcResult decal_query(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    Json filter = params.is_null() ? Json::object() : params;
    if (filter.is_object() && filter.contains("entity")) {
        auto e = resolve_entity(r, filter["entity"], "entity");
        if (!e) return std::unexpected(e.error());
        if (filter.size() > 1) return bad_params("entity: give it alone");
        if (!r.all_of<scene::Decal>(*e)) return bad_params("entity: has no decal");
        return Json{{"decals", Json::array({report(r, *e)})}, {"total", 1}};
    }
    std::size_t total = 0;
    auto found = scene::query_decals(r, filter, &total);
    if (!found) return bad_params(found.error().message);
    Json list = Json::array();
    for (const entt::entity e : *found) list.push_back(report(r, e));
    return Json{{"decals", std::move(list)}, {"total", total}};
}

} // namespace

void register_decal_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("decal.place",
                      "Place a decal: position (centre on the surface), normal?, size? [w, h] m, "
                      "depth? m, rotation_deg?, name?, plus any decal field (albedo, normal_map, "
                      "orm, color, opacity, roughness, metallic, channels, ...). Returns its "
                      "report.",
                      [ctx](const Json& p) { return decal_place(*ctx, p); });
    server.add_method("decal.edit",
                      "Edit a decal {entity, ...}: any placement field (position, normal, size, "
                      "depth, rotation_deg) or decal field; all or nothing. Returns its report.",
                      [ctx](const Json& p) { return decal_edit(*ctx, p); });
    server.add_method("decal.remove",
                      "Remove a decal {entity, keep_entity?}: the entity goes too when nothing else "
                      "is on it. Returns {removed, destroyed}.",
                      [ctx](const Json& p) { return decal_remove(*ctx, p); });
    server.add_method("decal.query",
                      "Decals in draw order: {entity}, {at: [x,y,z]} (boxes containing the point), "
                      "{near: [x,y,z], radius?} or every one; limit? (default 256). Returns "
                      "{decals: [report...], total}.",
                      [ctx](const Json& p) { return decal_query(*ctx, p); });
}

} // namespace engine::remote::world
