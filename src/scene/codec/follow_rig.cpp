// Codec component `follow_rig`: Third-person follow camera driving the entity: target, pivot and shoulder offsets, yaw / pitch / distance with limits, springs, look-ahead, collision.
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

std::expected<void, core::Error> register_follow_rig(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "follow_rig",
                         .summary = "Third-person follow camera driving the entity: target, pivot and shoulder "
                                    "offsets, yaw / pitch / distance with limits, springs, look-ahead, collision",
                         .addable = true,
                         .writable = true,
                         .order = 2730,
                         .after = {"camera"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& options) {
        return detail::encode_follow_rig(r, r.get<FollowRig>(e), options.include_read_only);
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "follow_rig";
        return detail::merge<FollowRig>(r, e, v, name, strict, [&r, e](core::JsonFields& f, FollowRig& rig) {
            detail::decode_follow_rig(f, r, e, rig);
        });
    };
    return registry.add(typed_codec<FollowRig>(std::move(codec)));
}

} // namespace engine::scene::codec
