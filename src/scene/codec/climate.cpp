// Codec component `climate`: Climate curves over the year (on the season's entity).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/season_json.hpp"
#include "engine/weather/climate.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;

} // namespace

std::expected<void, core::Error> register_climate(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "climate",
                         .summary = "Climate curves over the year (on the season's entity): temperature, "
                                    "diurnal range, precipitation chance, clouds, wind",
                         .addable = true,
                         .writable = true,
                         .order = 2120,
                         // Read on the season's entity.
                         .after = {"season"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        return json(encode_climate(r.get<weather::Climate>(e)));
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "climate";
        return merge<weather::Climate>(r, e, v, name, strict, decode_climate);
    };
    return registry.add(typed_codec<weather::Climate>(std::move(codec)));
}

} // namespace engine::scene::codec
