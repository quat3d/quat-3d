// Codec component `follow_rig_input`: Input actions that drive the entity's follow_rig (orbit, pitch, zoom).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "scene/component_json_follow_rig.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;

} // namespace

std::expected<void, core::Error> register_follow_rig_input(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "follow_rig_input",
                         .summary = "Input actions that drive the entity's follow_rig (orbit, pitch, zoom)",
                         .addable = true,
                         .writable = true,
                         .order = 2830,
                         .after = {"follow_rig"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        return detail::encode_follow_rig_input(r.get<FollowRigInput>(e));
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "follow_rig_input";
        return detail::merge<FollowRigInput>(r, e, v, name, strict, detail::decode_follow_rig_input);
    };
    return registry.add(typed_codec<FollowRigInput>(std::move(codec)));
}

} // namespace engine::scene::codec
