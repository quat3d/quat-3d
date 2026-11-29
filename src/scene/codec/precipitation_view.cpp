// Codec component `precipitation_view`: per-camera precipitation (R13.2).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/precipitation_view.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::JsonFields;

} // namespace

std::expected<void, core::Error> register_precipitation_view(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "precipitation_view",
                         .summary = "Rain and snow seen through this camera: on / off, intensity "
                                    "and splash multipliers",
                         .addable = true,
                         .writable = true,
                         .order = 850};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const PrecipitationView& v = r.get<PrecipitationView>(e);
        return json({{"enabled", v.enabled}, {"intensity", v.intensity}, {"splashes", v.splashes}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "precipitation_view";
        return merge<PrecipitationView>(r, e, v, name, strict, [](JsonFields& f, PrecipitationView& p) {
            f.boolean("enabled", p.enabled)
                .number("intensity", p.intensity, 0.0F, 2.0F)
                .number("splashes", p.splashes, 0.0F, 2.0F);
        });
    };
    return registry.add(typed_codec<PrecipitationView>(std::move(codec)));
}

} // namespace engine::scene::codec
