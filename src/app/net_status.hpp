#pragma once

// net.status (#507): the remote endpoint's view of the game's NetSession.

#include <entt/entity/entity.hpp>

#include "engine/remote/world_commands.hpp"

namespace engine::net {
class NetSession;
} // namespace engine::net

namespace quat::app {

// What `session` holds now; `character` is the player character the session
// drives (entt::null: none).
[[nodiscard]] engine::remote::NetStatus net_status_of(const engine::net::NetSession& session,
                                                      entt::entity character);

} // namespace quat::app
