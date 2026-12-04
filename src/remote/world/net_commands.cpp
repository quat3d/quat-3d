// net.status (#507): the networked session's state, so tools (and the
// two-process end-to-end test) can see whether this process hosts or joined,
// who is connected and who controls the player character.

#include <string>

#include "engine/core/json_fields.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] const char* role_name(NetStatus::Role role) {
    switch (role) {
    case NetStatus::Role::host:
        return "host";
    case NetStatus::Role::client:
        return "client";
    case NetStatus::Role::offline:
        break;
    }
    return "offline";
}

RpcResult net_status(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!ctx.services.net_status) return unavailable("net status");
    const NetStatus s = ctx.services.net_status();
    Json out{{"role", role_name(s.role)},
             {"character", s.character ? entity_json(*s.character) : Json(nullptr)}};
    switch (s.role) {
    case NetStatus::Role::host:
        out["peers"] = s.peers;
        out["authenticated"] = s.authenticated;
        out["player_owner"] = s.player_owner ? Json(*s.player_owner) : Json(nullptr);
        break;
    case NetStatus::Role::client:
        out["in_session"] = s.in_session;
        out["end_reason"] = s.end_reason;
        out["end_reason_name"] = s.end_reason == 0 ? Json(nullptr) : Json(s.end_reason_name);
        out["replicated_targets"] = s.replicated_targets;
        break;
    case NetStatus::Role::offline:
        break;
    }
    return out;
}

} // namespace

void register_net_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("net.status",
                      "Networked session state: {role: offline | host | client, character} plus, "
                      "host: {peers, authenticated, player_owner | null}; client: {in_session, "
                      "end_reason, end_reason_name | null, replicated_targets}.",
                      [ctx](const Json& p) { return net_status(*ctx, p); });
}

} // namespace engine::remote::world
