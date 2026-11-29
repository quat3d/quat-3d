// Codec component `season`: The scene's season (one per scene): year phase from the clock, a fast year or held; drives the weather from the climate.
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/season.hpp"
#include "engine/scene/season_json.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;

} // namespace

std::expected<void, core::Error> register_season(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "season",
                         .summary = "The scene's season (one per scene): year phase from the clock, a fast "
                                    "year or held; drives the weather from the climate",
                         .addable = true,
                         .writable = true,
                         .order = 2110,
                         // Derived from the clock's Sun: listed after it.
                         .after = {"world_clock"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        return json(encode_season(r.get<SeasonState>(e)));
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "season";
        // One season per scene: a second entity cannot take the component.
        if (const entt::entity owner = find_season(r); owner != entt::null && owner != e) {
            return std::unexpected(core::Error{
                "season: the scene already has its season on entity " +
                std::to_string(entt::to_integral(owner)) + " (edit that one, or remove it first)"});
        }
        return merge<SeasonState>(r, e, v, name, strict, decode_season);
    };
    return registry.add(typed_codec<SeasonState>(std::move(codec)));
}

} // namespace engine::scene::codec
