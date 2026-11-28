// Codec component `terrain_edits`: the terrain's ordered edit stamps
// (ROADMAP G19.1, docs/terrain-edits.md). Registered by the generated
// engine_components.cpp (ROADMAP S9); see src/scene/codec/README.md.

#include <expected>
#include <utility>

#include "engine/scene/component_registry.hpp"
#include "engine/scene/terrain_edits.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

std::expected<void, core::Error> register_terrain_edits(ComponentRegistry& registry) {
    // After `terrain`: the stamps are in its local frame, on its entity.
    ComponentCodec codec{.name = "terrain_edits",
                         .summary = "The terrain's ordered edit stamps (flatten, raise, lower, "
                                    "smooth, paint) in terrain-local metres",
                         .addable = true,
                         .writable = true,
                         .order = 1750,
                         .after = {"terrain"}};
    return registry.add(detail::field_codec<TerrainEditLayer>(
        std::move(codec), encode_terrain_edits, decode_terrain_edits));
}

} // namespace engine::scene::codec
