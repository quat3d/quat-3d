// net.status (#507): what the app reports for a real NetSession on each end
// of a loopback join, and for a join refused for its token.

#include <chrono>
#include <optional>
#include <string>
#include <thread>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "app/net_status.hpp"
#include "engine/net/session.hpp"
#include "engine/scene/components.hpp"
#include "net/loopback.hpp"

namespace {

namespace net = engine::net;
using Role = engine::remote::NetStatus::Role;

constexpr float k_frame = 0.05F;

struct End {
    entt::registry                 registry;
    entt::entity                   player = entt::null;
    std::optional<net::NetSession> session;

    End() {
        player = registry.create();
        registry.emplace<engine::scene::Transform>(player);
        registry.emplace<engine::scene::CharacterController>(player);
    }
    void frame() {
        session->update(registry, nullptr, player, k_frame);
        session->publish(registry, k_frame);
    }
};

[[nodiscard]] std::optional<net::NetSession> join(End& end, std::uint16_t port, std::string token) {
    net::JoinConfig config;
    config.host = "127.0.0.1";
    config.port = port;
    config.token = std::move(token);
    auto session = net::NetSession::join(end.registry, config);
    EXPECT_TRUE(session.has_value()) << (session ? "" : session.error().message);
    return session ? std::optional<net::NetSession>(std::move(*session)) : std::nullopt;
}

template <typename Done>
void pump(End& host, End& client, Done done) {
    for (int i = 0; i < 2000 && !done(); ++i) {
        client.frame();
        host.frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

TEST(NetStatusOf, OfflineReportsTheRoleAndTheCharacter) {
    const net::NetSession offline;
    auto s = quat::app::net_status_of(offline, entt::null);
    EXPECT_EQ(s.role, Role::offline);
    EXPECT_FALSE(s.character.has_value());
    s = quat::app::net_status_of(offline, entt::entity{3});
    EXPECT_EQ(s.character, std::optional<entt::entity>(entt::entity{3}));
}

TEST(NetStatusOf, ReportsBothEndsOfAJoinAndARefusal) {
    End host;
    net::HostConfig config;
    config.access.join_token = "letmein";
    config.access.auth_timeout = 60.0F;
    // NetSession::host fails before touching the registry when its listen
    // does, so retrying on another port is safe.
    auto hosted = quat::test::on_free_port([&](std::uint16_t port) {
        config.server.port = port;
        return net::NetSession::host(host.registry, config);
    });
    ASSERT_TRUE(hosted.has_value()) << hosted.error().message;
    host.session.emplace(std::move(*hosted));

    auto s = quat::app::net_status_of(*host.session, host.player);
    EXPECT_EQ(s.role, Role::host);
    EXPECT_EQ(s.authenticated, 0U);
    EXPECT_FALSE(s.player_owner.has_value());
    EXPECT_EQ(s.character, std::optional<entt::entity>(host.player));

    End client;
    client.session = join(client, config.server.port, "letmein");
    ASSERT_TRUE(client.session.has_value());
    pump(host, client, [&] {
        return client.session->in_session() && host.session->owner() != net::invalid_client;
    });
    s = quat::app::net_status_of(*host.session, host.player);
    EXPECT_EQ(s.peers, 1U);
    EXPECT_EQ(s.authenticated, 1U);
    ASSERT_TRUE(s.player_owner.has_value());
    EXPECT_EQ(*s.player_owner, host.session->owner());
    const auto c = quat::app::net_status_of(*client.session, client.player);
    EXPECT_EQ(c.role, Role::client);
    EXPECT_TRUE(c.in_session);
    EXPECT_EQ(c.end_reason, 0);
    EXPECT_TRUE(c.end_reason_name.empty());

    End intruder;
    intruder.session = join(intruder, config.server.port, "guess");
    ASSERT_TRUE(intruder.session.has_value());
    pump(host, intruder, [&] { return intruder.session->end_reason() != 0; });
    const auto r = quat::app::net_status_of(*intruder.session, intruder.player);
    EXPECT_FALSE(r.in_session);
    EXPECT_EQ(r.end_reason, static_cast<std::int32_t>(net::CloseReason::auth_failed));
    EXPECT_EQ(r.end_reason_name, "authentication failed");
    s = quat::app::net_status_of(*host.session, host.player);
    EXPECT_EQ(s.authenticated, 1U) << "the refused join left the session alone";
}

} // namespace
