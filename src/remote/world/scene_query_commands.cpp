// scene.query — entities by component set, field predicates and spatial
// filters (ROADMAP A14.2, issue #326). The query language lives in
// engine/scene/scene_query.hpp (shared with Lua's scene.query); this module
// adds the reply: the page, and the fields the caller asked for.

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_query.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_fields = 32;

// One requested field: a component, optionally a path inside it.
struct FieldRequest {
    std::string                  key; // as written: the reply's `values` key
    const scene::ComponentCodec* codec = nullptr;
    std::vector<std::string>     path;
};

[[nodiscard]] std::expected<std::vector<FieldRequest>, RpcError> parse_fields(const Json* list) {
    std::vector<FieldRequest> out;
    if (list == nullptr || list->is_null()) return out;
    if (!list->is_array() || list->size() > k_max_fields) {
        return bad_params("fields: expected an array of at most " + std::to_string(k_max_fields) +
                          " strings, each a component (\"health\") or a path in one "
                          "(\"transform.position.y\")");
    }
    const scene::ComponentRegistry& registry = scene::component_registry();
    for (std::size_t i = 0; i < list->size(); ++i) {
        const std::string where = "fields[" + std::to_string(i) + "]";
        const Json& item = (*list)[i];
        if (!item.is_string() || item.get_ref<const std::string&>().empty()) {
            return bad_params(where + ": expected a non-empty string");
        }
        const std::string& key = item.get_ref<const std::string&>();
        auto path = scene::parse_field_path(key, where, 9);
        if (!path) return bad_params(path.error().message);
        FieldRequest req{.key = key, .codec = registry.find(path->front()), .path = {}};
        if (req.codec == nullptr) {
            std::string known;
            for (const auto& info : registry.infos()) {
                known += (known.empty() ? "" : ", ") + std::string(info.name);
            }
            return bad_params(where + ": unknown component '" + path->front() + "' (known: " + known + ")");
        }
        req.path.assign(path->begin() + 1, path->end());
        out.push_back(std::move(req));
    }
    return out;
}

[[nodiscard]] Json values_json(const entt::registry& r, entt::entity e,
                               const std::vector<FieldRequest>& fields) {
    Json values = Json::object();
    // Each component is encoded once however many of its fields are asked for.
    std::vector<std::pair<const scene::ComponentCodec*, Json>> encoded;
    for (const FieldRequest& f : fields) {
        if (!f.codec->has(r, e)) {
            values[f.key] = nullptr;
            continue;
        }
        const Json* component = nullptr;
        for (const auto& [codec, value] : encoded) {
            if (codec == f.codec) component = &value;
        }
        if (component == nullptr) {
            encoded.emplace_back(f.codec, f.codec->encode(r, e, scene::EncodeOptions{}));
            component = &encoded.back().second;
        }
        const Json* v = scene::resolve_field_path(*component, f.path);
        values[f.key] = v != nullptr ? *v : Json(nullptr);
    }
    return values;
}

RpcResult scene_query(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    // `fields` and `components` shape the reply; the rest is the query.
    const Json* fields_param = nullptr;
    bool with_components = false;
    if (params.is_object()) {
        if (const auto it = params.find("fields"); it != params.end()) fields_param = &*it;
        if (const auto it = params.find("components"); it != params.end()) {
            if (!it->is_boolean()) return bad_params("components: expected true or false");
            with_components = it->get<bool>();
        }
    }
    auto query = scene::parse_query(params.is_null() ? Json::object() : params,
                                    scene::component_registry(), {}, {"fields", "components"});
    if (!query) return bad_params(query.error().message);
    auto fields = parse_fields(fields_param);
    if (!fields) return std::unexpected(fields.error());

    auto ran = scene::run_query(r, *query);
    if (!ran) return bad_params(ran.error().message);
    const scene::QueryResult& result = *ran;
    Json entities = Json::array();
    for (const scene::QueryHit& hit : result.hits) {
        const auto* name = r.try_get<scene::Name>(hit.entity);
        Json entry = {{"id", entity_json(hit.entity)},
                      {"name", name != nullptr ? name->value : std::string()},
                      {"world_position", vec3_json(hit.world_position)}};
        if (query->near_point) entry["distance"] = hit.distance;
        if (with_components) {
            Json names = Json::array();
            for (std::string_view n : scene::component_names(r, hit.entity)) names.push_back(std::string(n));
            entry["components"] = std::move(names);
        }
        if (!fields->empty()) entry["values"] = values_json(r, hit.entity, *fields);
        entities.push_back(std::move(entry));
    }
    // Keyset paging (`next_cursor`) never skips or repeats an entity when the
    // scene changes between pages; `next_offset` is kept for offset paging.
    const bool more = result.next.has_value();
    Json out = {{"total", result.total},
                {"scanned", result.scanned},
                {"next_cursor", more ? Json(scene::encode_query_cursor(*result.next)) : Json(nullptr)},
                {"next_offset", more && !query->after ? Json(query->offset + result.hits.size()) : Json(nullptr)},
                {"entities", std::move(entities)}};
    if (!result.warnings.empty()) out["warnings"] = result.warnings;
    return out;
}

} // namespace

void register_scene_query_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("scene.query",
                      "Query entities: {all?, any?, none?: [components], name?, name_contains?, "
                      "where?: [predicates], near?: {point, radius}, box?: {min, max}, "
                      "sort?: id|name|distance, cursor? | offset?, limit?=100 (<=1000), fields?, "
                      "components?} -> {total, scanned, next_cursor, next_offset, entities:[{id, name, "
                      "world_position, distance?, components?, values?}], warnings?}.",
                      [ctx](const Json& p) { return scene_query(*ctx, p); });
}

} // namespace engine::remote::world
