// scatter.* (ROADMAP R9.5): paint and inspect scatter layers. The Scatter,
// ScatterMasks and ScatterBrush components themselves are edited through
// scene.update like any component; these methods add what a painting client
// needs: append a stroke in world coordinates, undo strokes, and read what
// the last generation produced. See docs/remote-control.md and
// docs/scatter.md.

#include <algorithm>
#include <cmath>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scatter.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_reply_strokes = 256;

// {entity, op?=add, centre: [x, z] (world), radius?=2, density?=0.5,
// strength?=1, seed? (default: derived from the brush)}.
RpcResult scatter_stroke(Context& ctx, const Json& params) {
    entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    if (!e) return std::unexpected(e.error());
    scene::ScatterStroke stroke;
    glm::vec2 centre(0.0F);
    bool has_seed = false;
    scene::read_stroke_options(f, stroke, has_seed);
    f.known({"centre"});
    if (const Json* c = f.raw("centre"); c == nullptr) {
        f.fail("centre", "required: [x, z] in world space");
    } else if (!c->is_array() || c->size() != 2 || !core::JsonFields::read_float((*c)[0], centre.x) ||
               !core::JsonFields::read_float((*c)[1], centre.y) || std::abs(centre.x) > 1.0e6F ||
               std::abs(centre.y) > 1.0e6F) {
        f.fail("centre", "expected [x, z] in world space (finite, within 1e6)");
    }
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto& brush = r.get_or_emplace<scene::ScatterBrush>(*e);
    if (brush.strokes.size() >= scene::k_scatter_max_strokes) {
        return bad_params("entity: the brush already holds " + std::to_string(scene::k_scatter_max_strokes) +
                          " strokes (bake or clear it)");
    }
    if (!has_seed) stroke.seed = scene::next_stroke_seed(brush);
    // Strokes are stored relative to the entity, so the layer moves with it.
    const glm::vec3 origin(world_matrix(r, *e)[3]);
    stroke.centre = centre - glm::vec2(origin.x, origin.z);
    brush.strokes.push_back(stroke);
    return Json{{"entity", entity_json(*e)}, {"strokes", brush.strokes.size()}, {"seed", stroke.seed}};
}

// {entity, count?=1}: removes the last `count` strokes (undo).
RpcResult scatter_undo(Context& ctx, const Json& params) {
    entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    if (!e) return std::unexpected(e.error());
    std::uint32_t count = 1;
    f.integer("count", count, 1, static_cast<std::int64_t>(scene::k_scatter_max_strokes));
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto* brush = r.try_get<scene::ScatterBrush>(*e);
    if (brush == nullptr) {
        return rpc_fail(rpc_code::not_found, "entity: entity " + std::to_string(entt::to_integral(*e)) +
                                                 " has no scatter_brush (paint one: scatter.stroke)");
    }
    const std::size_t removed = scene::undo_strokes(*brush, count);
    return Json{{"entity", entity_json(*e)}, {"removed", removed}, {"strokes", brush->strokes.size()}};
}

// {entity}: what the last generation produced.
RpcResult scatter_info(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    if (!e) return std::unexpected(e.error());
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    const auto* sc = r.try_get<scene::Scatter>(*e);
    const auto* brush = r.try_get<scene::ScatterBrush>(*e);
    if (sc == nullptr && brush == nullptr) {
        return rpc_fail(rpc_code::not_found, "entity: entity " + std::to_string(entt::to_integral(*e)) +
                                                 " has no scatter or scatter_brush");
    }
    const auto* mesh = r.try_get<scene::InstancedMesh>(*e);
    const auto* status = r.try_get<scene::ScatterStatus>(*e);
    const auto* masks = r.try_get<scene::ScatterMasks>(*e);
    Json out{{"entity", entity_json(*e)},
             {"instances", mesh != nullptr ? mesh->instances.size() : 0U},
             {"generation", sc != nullptr ? sc->generation : brush->generation},
             {"from_scatter", status != nullptr ? status->base : 0U},
             {"after_brush", status != nullptr ? status->brushed : 0U},
             {"masks", masks != nullptr ? masks->masks.size() : 0U},
             {"strokes", brush != nullptr ? brush->strokes.size() : 0U}};
    if (status != nullptr && !status->warning.empty()) out["warning"] = status->warning;
    if (brush != nullptr) {
        // The newest strokes (as the scene file stores them).
        const std::string only[] = {"scatter_brush"};
        scene::EncodeOptions opts;
        opts.only = only;
        Json encoded = scene::encode_components(r, *e, opts);
        Json& list = encoded["scatter_brush"]["strokes"];
        if (list.size() > k_max_reply_strokes) {
            list.erase(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(list.size() - k_max_reply_strokes));
        }
        out["recent_strokes"] = std::move(list);
    }
    return out;
}

} // namespace

void register_scatter_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("scatter.stroke",
                      "Paint a scatter brush stroke: {entity, centre: [x, z] (world), op?: add | erase, radius?=2, "
                      "density?=0.5 (add, per m^2), strength?=1 (erase), seed?} -> {entity, strokes, seed}. Adds a "
                      "scatter_brush when the entity has none; the placements regenerate next frame.",
                      [ctx](const Json& p) { return scatter_stroke(*ctx, p); });
    server.add_method("scatter.undo",
                      "Remove the last strokes of a scatter brush: {entity, count?=1} -> {entity, removed, strokes}.",
                      [ctx](const Json& p) { return scatter_undo(*ctx, p); });
    server.add_method("scatter.info",
                      "What an entity's scatter / brush last generated: {entity} -> {instances, generation, "
                      "from_scatter, after_brush, masks, strokes, recent_strokes?, warning?}.",
                      [ctx](const Json& p) { return scatter_info(*ctx, p); });
}

} // namespace engine::remote::world
