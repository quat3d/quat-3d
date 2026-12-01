#pragma once

// Follow rig components of the component JSON codec: follow_rig and
// follow_rig_input (G15.2).

#include <entt/entity/fwd.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/scene/follow_rig.hpp"

namespace engine::scene::detail {

[[nodiscard]] nlohmann::json encode_follow_rig(const entt::registry& registry, const FollowRig& rig);
// `self` is the rig's entity (a rig cannot follow itself); `target` resolves
// against `registry`.
void decode_follow_rig(core::JsonFields& fields, const entt::registry& registry, entt::entity self,
                       FollowRig& rig);

[[nodiscard]] nlohmann::json encode_follow_rig_input(const FollowRigInput& input);
void decode_follow_rig_input(core::JsonFields& fields, FollowRigInput& input);

} // namespace engine::scene::detail
