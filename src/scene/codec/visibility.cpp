// Codec component `visibility`: Hides an entity and its children, or disables it (E8.4b).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::JsonFields;

} // namespace

std::expected<void, core::Error> register_visibility(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "visibility",
                         .summary = "Visible / enabled flags, inherited by children (draw and "
                                    "simulation honour them from E8.4b2 on)",
                         .addable = true,
                         .writable = true,
                         .order = 2980};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const Visibility& v = r.get<Visibility>(e);
        return json({{"visible", v.visible}, {"enabled", v.enabled}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "visibility";
        return merge<Visibility>(r, e, v, name, strict, [](JsonFields& f, Visibility& s) {
            f.boolean("visible", s.visible);
            f.boolean("enabled", s.enabled);
        });
    };
    return registry.add(typed_codec<Visibility>(std::move(codec)));
}

} // namespace engine::scene::codec
