// terrain.get / terrain.set (ROADMAP R27.1): read and edit the scene's
// terrain shape — the classic or vista synthesis parameters (relief, ridge
// sharpness, erosion steps / rate, world seed...) — through the `terrain`
// component codec, so every field is range-checked with the same precise
// errors scene files get, and a shape change regenerates the terrain.

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] Json terrain_json(const entt::registry& r, entt::entity e) {
    const std::vector<std::string> only{"terrain"};
    Json all = scene::encode_components(r, e, {.only = only});
    return all.contains("terrain") ? all["terrain"] : Json(nullptr);
}

[[nodiscard]] std::unexpected<RpcError> no_terrain(std::string_view method) {
    return rpc_fail(rpc_code::not_found,
                    std::string(method) +
                        ": the scene has no terrain (no entity has a `terrain` component); add "
                        "one with scene.create");
}

RpcResult terrain_get(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    const entt::registry& r = ctx.scene->registry();
    const std::optional<TerrainRef> terrain = find_terrain(r);
    if (!terrain) return Json{{"present", false}};
    return Json{{"present", true},
                {"entity", entity_json(terrain->entity)},
                {"regenerating", terrain->regenerating},
                {"terrain", terrain_json(r, terrain->entity)}};
}

RpcResult terrain_set(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    const Json* fields = f.raw("fields");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (fields == nullptr || !fields->is_object() || fields->empty()) {
        return bad_params("fields: expected a non-empty object of terrain fields, e.g. "
                          "{\"synthesis\": \"vista\", \"relief\": 2500} (see terrain.get)");
    }
    entt::registry& r = ctx.scene->registry();
    const std::optional<TerrainRef> terrain = find_terrain(r);
    if (!terrain) return no_terrain("terrain.set");
    // Strict: an unknown or mistyped field fails the whole request, unchanged.
    const scene::Terrain before = r.get<scene::Terrain>(terrain->entity);
    if (auto ok = scene::apply_component(r, terrain->entity, "terrain", *fields, true); !ok) {
        return bad_params(ok.error().message);
    }
    // Project texture sets (#295) must exist in the project; else undo.
    if (auto ok = check_material_texture_sets(ctx, r.get<scene::Terrain>(terrain->entity).material);
        !ok) {
        r.replace<scene::Terrain>(terrain->entity, before);
        return std::unexpected(ok.error());
    }
    const scene::Terrain& t = r.get<scene::Terrain>(terrain->entity);
    return Json{{"entity", entity_json(terrain->entity)},
                {"regenerating", t.regenerate},
                {"terrain", terrain_json(r, terrain->entity)}};
}

} // namespace

void register_terrain_shape_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("terrain.get",
                      "The terrain's shape and synthesis parameters: {present, entity, "
                      "regenerating, terrain:{...the `terrain` component fields}}.",
                      [ctx](const Json& p) { return terrain_get(*ctx, p); });
    server.add_method("terrain.set",
                      "Edit terrain fields: {fields:{synthesis, relief, ridge_sharpness, detail, "
                      "gullies, world_seed, erosion_steps, erosion_rate, ...}} -> {entity, "
                      "regenerating, terrain}. Validated like scene files; shape changes "
                      "regenerate the terrain. `material` layers may name project texture-set "
                      "folders (terrain.texture_sets), which must exist.",
                      [ctx](const Json& p) { return terrain_set(*ctx, p); });
}

} // namespace engine::remote::world
