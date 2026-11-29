// Codec component `scatter_masks`: inclusion / exclusion masks of the
// entity's scatter and brush (ROADMAP R9.5; format in scatter_json.cpp and
// docs/scatter.md). Registered by the generated engine_components.cpp
// (ROADMAP S9); see src/scene/codec/README.md.

#include <expected>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "scene/component_json_internal.hpp"
#include "scene/scatter_json.hpp"

namespace engine::scene::codec {

std::expected<void, core::Error> register_scatter_masks(ComponentRegistry& registry) {
    using namespace detail;
    ComponentCodec codec{.name = "scatter_masks",
                         .summary = "Masks that keep the entity's scatter and brush off (or inside) curves, "
                                    "polygons, boxes, spheres and terrain paint",
                         .addable = true,
                         .writable = true,
                         .order = 510,
                         .after = {"scatter"}};
    return registry.add(field_codec<ScatterMasks>(
        std::move(codec),
        [](const ScatterMasks& m) {
            json list = json::array();
            for (const ScatterMask& mask : m.masks) list.push_back(encode_scatter_mask(mask));
            return json{{"masks", std::move(list)}};
        },
        [](core::JsonFields& f, ScatterMasks& m) { decode_scatter_masks(f, "masks", m.masks); }));
}

} // namespace engine::scene::codec
