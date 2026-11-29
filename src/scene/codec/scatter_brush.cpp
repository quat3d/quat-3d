// Codec component `scatter_brush`: a painted scatter layer of seeded add /
// erase strokes (ROADMAP R9.5; format in scatter_json.cpp and
// docs/scatter.md). Registered by the generated engine_components.cpp
// (ROADMAP S9); see src/scene/codec/README.md.

#include <expected>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scatter.hpp"
#include "scene/component_json_internal.hpp"
#include "scene/scatter_json.hpp"

namespace engine::scene::codec {

std::expected<void, core::Error> register_scatter_brush(ComponentRegistry& registry) {
    using namespace detail;
    ComponentCodec codec{.name = "scatter_brush",
                         .summary = "Painted placements of the entity's instanced mesh: replayable add / erase strokes",
                         .addable = true,
                         .writable = true,
                         .order = 520,
                         .after = {"instanced_mesh"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const ScatterBrush& b = r.get<ScatterBrush>(e);
        json strokes = json::array();
        for (const ScatterStroke& s : b.strokes) strokes.push_back(encode_scatter_stroke(s));
        return json({{"strokes", std::move(strokes)},
                     {"min_spacing", b.min_spacing},
                     {"scale", range_json(b.scale_range)},
                     {"random_yaw", b.random_yaw},
                     {"align_to_normal", b.align_to_normal},
                     {"base_offset", b.base_offset},
                     {"mirror", b.mirror},
                     {"slope", range_json(b.slope_deg)},
                     {"height", range_json(b.height_m)},
                     {"max_instances", b.max_instances}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        return merge<ScatterBrush>(r, e, v, "scatter_brush", strict, [](core::JsonFields& f, ScatterBrush& b) {
            decode_scatter_strokes(f, "strokes", b.strokes);
            f.number("min_spacing", b.min_spacing, 0.0F, 1000.0F);
            read_range(f, "scale", b.scale_range, 0.001F, 1000.0F);
            f.boolean("random_yaw", b.random_yaw);
            f.number("align_to_normal", b.align_to_normal, 0.0F, 1.0F);
            f.number("base_offset", b.base_offset, -1000.0F, 1000.0F);
            f.number("mirror", b.mirror, 0.0F, 1.0F);
            read_range(f, "slope", b.slope_deg, 0.0F, 90.0F);
            read_range(f, "height", b.height_m, -100000.0F, 100000.0F);
            f.integer("max_instances", b.max_instances, 0, static_cast<std::int64_t>(k_max_instances));
        });
    };
    codec.remove = [](entt::registry& r, entt::entity e) {
        // The placements stay (baked) when no scatter remains; with one, the
        // scatter regenerates without the painted strokes.
        return r.remove<ScatterBrush>(e) > 0;
    };
    return registry.add(typed_codec<ScatterBrush>(std::move(codec)));
}

} // namespace engine::scene::codec
