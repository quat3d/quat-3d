// net.status (#507): the networked session's state as the remote endpoint
// reports it, per role, from the app's WorldServices::net_status.

#include <gtest/gtest.h>

#include "engine/remote/world_commands.hpp"
#include "remote/world_fixture.hpp"

namespace {

using engine::remote::Json;
using engine::remote::NetStatus;
using engine::remote::rpc_code::invalid_params;
using engine::remote::rpc_code::unavailable;

class WorldNetStatus : public quat::test::WorldCommands {
protected:
    NetStatus status;
    void SetUp() override {
        services.net_status = [this] { return status; };
        register_commands();
    }
};

TEST_F(WorldNetStatus, OfflineReportsTheRoleOnly) {
    const Json s = ok("net.status");
    EXPECT_EQ(s["role"], "offline");
    EXPECT_TRUE(s["character"].is_null());
    EXPECT_FALSE(s.contains("peers"));
    EXPECT_FALSE(s.contains("in_session"));
}

TEST_F(WorldNetStatus, HostReportsPeersAndThePlayerOwner) {
    const entt::entity player = reg().create();
    status.role = NetStatus::Role::host;
    status.peers = 2;
    status.authenticated = 1;
    status.character = player;
    Json s = ok("net.status");
    EXPECT_EQ(s["role"], "host");
    EXPECT_EQ(s["peers"], 2);
    EXPECT_EQ(s["authenticated"], 1);
    EXPECT_TRUE(s["player_owner"].is_null()) << "no remote player yet: the host plays";
    EXPECT_EQ(entity(s["character"]), player);
    EXPECT_FALSE(s.contains("in_session"));

    status.player_owner = 7;
    s = ok("net.status");
    EXPECT_EQ(s["player_owner"], 7);
}

TEST_F(WorldNetStatus, ClientReportsTheSessionAndWhyItEnded) {
    status.role = NetStatus::Role::client;
    status.in_session = true;
    status.replicated_targets = 3;
    Json s = ok("net.status");
    EXPECT_EQ(s["role"], "client");
    EXPECT_EQ(s["in_session"], true);
    EXPECT_EQ(s["end_reason"], 0);
    EXPECT_TRUE(s["end_reason_name"].is_null());
    EXPECT_EQ(s["replicated_targets"], 3);
    EXPECT_FALSE(s.contains("peers"));

    status.in_session = false;
    status.end_reason = 1002;
    status.end_reason_name = "authentication failed";
    s = ok("net.status");
    EXPECT_EQ(s["in_session"], false);
    EXPECT_EQ(s["end_reason"], 1002);
    EXPECT_EQ(s["end_reason_name"], "authentication failed");
}

TEST_F(WorldNetStatus, ParametersAreRefusedAndAMissingServiceIsUnavailable) {
    (void)err("net.status", Json{{"role", "host"}}, invalid_params);
    services.net_status = nullptr;
    register_commands();
    (void)err("net.status", Json::object(), unavailable);
}

} // namespace
