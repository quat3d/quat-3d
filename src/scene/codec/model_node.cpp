// Codec component `model_node`: the glTF node an entity was spawned from (read-only).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string>
#include <utility>

#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;

} // namespace

std::expected<void, core::Error> register_model_node(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "model_node",
                         .summary = "The glTF node an entity was spawned from; animation channels reach it through this (read-only)",
                         .addable = false,
                         .writable = false,
                         .order = 2950,
                         .after = {"mesh"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const ModelNode& m = r.get<ModelNode>(e);
        json out = {{"gltf", asset_ref_json(m.gltf)}, {"node", m.node}};
        if (m.model_root) out["model_root"] = true;
        return out;
    };
    return registry.add(typed_codec<ModelNode>(std::move(codec)));
}

} // namespace engine::scene::codec
