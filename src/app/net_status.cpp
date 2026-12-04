// net.status (#507): the remote endpoint's view of the game's NetSession.

#include "app/net_status.hpp"

#include "engine/net/session.hpp"
#include "engine/net/transport.hpp"

namespace quat::app {

engine::remote::NetStatus net_status_of(const engine::net::NetSession& session,
                                        entt::entity character) {
    using Role = engine::remote::NetStatus::Role;
    engine::remote::NetStatus s;
    if (character != entt::null) s.character = character;
    if (session.hosting()) {
        s.role = Role::host;
        s.peers = static_cast<std::uint32_t>(session.access().peer_count());
        s.authenticated = static_cast<std::uint32_t>(session.access().recipients().size());
        if (session.owner() != engine::net::invalid_client) s.player_owner = session.owner();
    } else if (session.joined()) {
        s.role = Role::client;
        s.in_session = session.in_session();
        s.end_reason = session.end_reason();
        if (s.end_reason != 0) s.end_reason_name = engine::net::close_reason_name(s.end_reason);
        s.replicated_targets = static_cast<std::uint32_t>(session.replicated_targets());
    }
    return s;
}

} // namespace quat::app
