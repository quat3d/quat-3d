// Codec component `morph_weights`: the morph-target weights of an entity's mesh (#302).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;

// glTF does not bound weights; this keeps edits to shapes a mesh can show.
constexpr double k_weight_limit = 100.0;
constexpr std::size_t k_max_weights = 256; // the loader's limit on targets per mesh

} // namespace

std::expected<void, core::Error> register_morph_weights(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "morph_weights",
                         .summary = "Morph-target weights of the entity's mesh, one per target (blend shapes)",
                         .addable = true,
                         .writable = true,
                         .order = 2960,
                         .after = {"mesh"}};
    return registry.add(field_codec<MorphWeights>(
        std::move(codec),
        [](const MorphWeights& m) { return json{{"weights", m.weights}}; },
        [](core::JsonFields& f, MorphWeights& m) {
            f.numbers("weights", m.weights, 0, k_max_weights, -k_weight_limit, k_weight_limit,
                      "expected an array of at most 256 weights in [-100, 100], one per morph target");
        }));
}

} // namespace engine::scene::codec
