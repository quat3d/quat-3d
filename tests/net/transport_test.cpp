// GameNetworkingSockets transport over loopback: the encrypted handshake,
// reliable client -> server and unreliable server -> client delivery, and
// up-front refusal of oversized messages, the connection cap and admission
// (#75: eviction, per-address cap, backoff after failed authentication).

#include <chrono>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "engine/net/transport.hpp"
#include "net/loopback.hpp"
#include "support/expect_ok.hpp"

namespace {

using engine::net::NetEvent;

[[nodiscard]] bool is_message(const NetEvent& ev, const char (&text)[5]) {
    return ev.type == NetEvent::Type::message && ev.payload.size() == 4 &&
           std::memcmp(ev.payload.data(), text, 4) == 0;
}

class NetTransport : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_OK(pair.open());
        ASSERT_TRUE(pair.handshake()) << "loopback handshake never completed";
    }

    quat::test::LoopbackPair pair;
};

TEST_F(NetTransport, HandshakeConnectsBothEnds) {
    EXPECT_TRUE(pair.client->connected());
    EXPECT_NE(pair.id, engine::net::invalid_client);
}

TEST_F(NetTransport, ReliableClientMessageReachesTheServer) {
    const std::uint8_t ping[] = {'p', 'i', 'n', 'g'};
    ASSERT_TRUE(pair.client->send(ping, /*reliable=*/true)) << "reliable send refused";

    bool got_ping = false;
    for (int i = 0; i < 500 && !got_ping; ++i) {
        for (const NetEvent& ev : pair.server->poll()) {
            got_ping = got_ping || (is_message(ev, "ping") && ev.client == pair.id);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(got_ping) << "reliable message lost";
}

TEST_F(NetTransport, UnreliableSendAndBroadcastReachTheClient) {
    const std::uint8_t pong[] = {'p', 'o', 'n', 'g'};
    ASSERT_TRUE(pair.server->send(pair.id, pong, /*reliable=*/false));
    ASSERT_TRUE(pair.server->broadcast(pong, /*reliable=*/false));

    bool got_pong = false;
    for (int i = 0; i < 500 && !got_pong; ++i) {
        (void)pair.server->poll();
        for (const NetEvent& ev : pair.client->poll()) got_pong = got_pong || is_message(ev, "pong");
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(got_pong) << "unreliable message lost on loopback";
}

// Oversized messages are refused up front, not dropped silently.
TEST_F(NetTransport, OversizedMessagesAreRefused) {
    const std::vector<std::uint8_t> oversized(engine::net::max_message_bytes + 1, 0);
    EXPECT_FALSE(pair.server->send(pair.id, oversized, /*reliable=*/true));
    EXPECT_FALSE(pair.client->send(oversized, /*reliable=*/true));
}

// A disconnect tells the peer why.
TEST_F(NetTransport, DisconnectCarriesTheReason) {
    pair.server->disconnect(pair.id, engine::net::CloseReason::rate_limited);
    EXPECT_EQ(pair.server->connection_count(), 0U);
    std::int32_t reason = -1;
    for (int i = 0; i < 500 && reason == -1; ++i) {
        for (const NetEvent& ev : pair.client->poll()) {
            if (ev.type == NetEvent::Type::disconnected) reason = ev.end_reason;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_EQ(reason, static_cast<std::int32_t>(engine::net::CloseReason::rate_limited));
}

// --- host hardening (#68) ---------------------------------------------------

TEST(NetTransportConfig, DefaultsToLoopbackAndACap) {
    const engine::net::ServerConfig config;
    EXPECT_EQ(config.bind, "127.0.0.1");
    EXPECT_EQ(config.max_clients, engine::net::default_max_clients);
}

TEST(NetTransportConfig, InvalidConfigsAreRefused) {
    engine::net::ServerConfig config;
    config.port = quat::test::random_test_port();
    config.bind = "everywhere";
    EXPECT_FALSE(engine::net::NetServer::listen(config).has_value());
    config.bind = "127.0.0.1";
    config.max_clients = 0;
    EXPECT_FALSE(engine::net::NetServer::listen(config).has_value());
    config.max_clients = 1;
    config.port = 0; // GameNetworkingSockets cannot listen on an OS-chosen port
    const auto zero = engine::net::NetServer::listen(config);
    ASSERT_FALSE(zero.has_value());
    EXPECT_NE(zero.error().message.find("port 0"), std::string::npos) << zero.error().message;
    EXPECT_EQ(zero.error().kind, engine::net::ListenFailure::invalid_config);
    // validate() is the public check: it refuses port 0 itself (#488).
    const auto checked = engine::net::validate(config);
    ASSERT_FALSE(checked.has_value());
    EXPECT_NE(checked.error().message.find("port 0"), std::string::npos) << checked.error().message;
    config.port = quat::test::random_test_port();
    EXPECT_OK(engine::net::validate(config));
}

// #484: parallel test processes must not collide on ports. Test servers
// listen through on_free_port(): two get distinct ports and are reachable on
// the port they report, a taken port is refused (not shared) with the
// message on_free_port retries on, and only that failure is retried.
TEST(NetTransportConfig, TestServersFindAFreePort) {
    engine::net::ServerConfig ca;
    engine::net::ServerConfig cb;
    auto a = quat::test::listen_on_free_port(ca);
    ASSERT_OK(a);
    auto b = quat::test::listen_on_free_port(cb);
    ASSERT_OK(b);
    EXPECT_EQ(a->port(), ca.port);
    EXPECT_EQ(b->port(), cb.port);
    EXPECT_NE(a->port(), b->port());

    auto client = engine::net::NetClient::connect("127.0.0.1", b->port());
    ASSERT_OK(client);
    for (int i = 0; i < 500 && !client->connected(); ++i) {
        (void)a->poll();
        (void)b->poll();
        (void)client->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(client->connected());
    EXPECT_EQ(b->connection_count(), 1U);
    EXPECT_EQ(a->connection_count(), 0U);

    const auto taken = engine::net::NetServer::listen(a->port());
    ASSERT_FALSE(taken.has_value()) << "two servers on one port";
    EXPECT_EQ(taken.error().kind, engine::net::ListenFailure::socket_failed) << taken.error().message;
    EXPECT_TRUE(quat::test::port_taken(taken.error()));
    EXPECT_EQ(engine::net::NetServer().port(), 0) << "an invalid server has no port";

    // The retry: taken ports are skipped, any other failure is returned.
    int calls = 0;
    const auto found = quat::test::on_free_port([&](std::uint16_t port) {
        ++calls;
        return calls < 4 ? engine::net::NetServer::listen(a->port())
                         : engine::net::NetServer::listen(port);
    });
    ASSERT_OK(found);
    EXPECT_GE(calls, 4) << "three taken ports skipped";
    calls = 0;
    const auto other = quat::test::on_free_port([&](std::uint16_t) {
        ++calls;
        engine::net::ServerConfig bad;
        bad.port = quat::test::random_test_port();
        bad.bind = "nowhere";
        return engine::net::NetServer::listen(bad);
    });
    EXPECT_FALSE(other.has_value());
    EXPECT_EQ(calls, 1) << "a bad config is not a taken port";
    EXPECT_EQ(other.error().kind, engine::net::ListenFailure::invalid_config);
}

// #488: the retry keys on the failure kind, not on message text, and says so
// when it runs out of ports. Transport-free: the listen is a stand-in.
TEST(NetTransportConfig, FreePortSearchKeysOnTheKindAndReportsExhaustion) {
    int calls = 0;
    const auto exhausted = quat::test::on_free_port([&](std::uint16_t) {
        ++calls;
        return std::expected<int, engine::net::ListenError>(std::unexpected(engine::net::ListenError{
            engine::net::ListenFailure::socket_failed, "any wording at all"}));
    });
    ASSERT_FALSE(exhausted.has_value());
    EXPECT_EQ(calls, quat::test::k_port_attempts) << "every taken port is retried";
    const std::string& message = exhausted.error().message;
    EXPECT_NE(message.find(std::to_string(quat::test::k_port_attempts) + " random ports"), std::string::npos)
        << message;
    EXPECT_NE(message.find("20000"), std::string::npos) << message;
    EXPECT_NE(message.find("any wording at all"), std::string::npos) << "the last failure is kept";

    calls = 0;
    const auto refused = quat::test::on_free_port([&](std::uint16_t) {
        ++calls;
        return std::expected<int, engine::net::ListenError>(std::unexpected(engine::net::ListenError{
            engine::net::ListenFailure::invalid_config, "listen socket creation failed"}));
    });
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(calls, 1) << "the message text no longer decides the retry";
    EXPECT_EQ(refused.error().message, "listen socket creation failed");
}

// Binding every interface is possible when asked for; loopback still reaches it.
TEST(NetTransportConfig, AllInterfacesOptIn) {
    engine::net::ServerConfig config;
    config.bind = "0.0.0.0";
    auto server = quat::test::listen_on_free_port(config);
    ASSERT_OK(server);
    auto client = engine::net::NetClient::connect("127.0.0.1", server->port());
    ASSERT_OK(client);
    for (int i = 0; i < 500 && !client->connected(); ++i) {
        (void)server->poll();
        (void)client->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(client->connected());
}

// The (max_clients + 1)th connection is refused with server_full when every
// slot holds an authenticated peer; the first one is unaffected, and its slot is free again once it leaves.
TEST(NetTransportConfig, ConnectionsBeyondTheCapAreRefused) {
    engine::net::ServerConfig config;
    config.max_clients = 1;
    auto server = quat::test::listen_on_free_port(config);
    ASSERT_OK(server);

    auto first = engine::net::NetClient::connect("127.0.0.1", server->port());
    ASSERT_OK(first);
    engine::net::ClientId first_id = engine::net::invalid_client;
    for (int i = 0; i < 500 && !(first->connected() && first_id != 0); ++i) {
        for (const NetEvent& ev : server->poll()) {
            if (ev.type == NetEvent::Type::connected) first_id = ev.client;
        }
        (void)first->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_TRUE(first->connected());
    // Authenticated: never evicted to make room (#75), so the cap refuses.
    server->mark_authenticated(first_id);

    auto second = engine::net::NetClient::connect("127.0.0.1", server->port());
    ASSERT_OK(second);
    std::int32_t refused = -1;
    for (int i = 0; i < 1000 && refused == -1; ++i) {
        (void)server->poll();
        (void)first->poll();
        for (const NetEvent& ev : second->poll()) {
            if (ev.type == NetEvent::Type::disconnected) refused = ev.end_reason;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_EQ(refused, static_cast<std::int32_t>(engine::net::CloseReason::server_full));
    EXPECT_FALSE(second->connected());
    EXPECT_TRUE(first->connected());
    EXPECT_EQ(server->connection_count(), 1U);

    // The slot frees up when the first client leaves.
    first.value() = engine::net::NetClient();
    for (int i = 0; i < 1000 && server->connection_count() != 0; ++i) {
        (void)server->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_EQ(server->connection_count(), 0U);
    auto third = engine::net::NetClient::connect("127.0.0.1", server->port());
    ASSERT_OK(third);
    for (int i = 0; i < 500 && !third->connected(); ++i) {
        (void)server->poll();
        (void)third->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(third->connected());
}

// ---- Admission (#75) ---------------------------------------------------------

struct Joined {
    std::optional<engine::net::NetClient> client;
    engine::net::ClientId                 id = engine::net::invalid_client; // server side
};

// Connects a client and pumps both ends until the handshake completes (or the
// client is closed). Server events for other clients go to `seen`.
[[nodiscard]] Joined join(engine::net::NetServer& server, std::uint16_t port,
                          std::vector<NetEvent>* seen = nullptr) {
    Joined j;
    auto c = engine::net::NetClient::connect("127.0.0.1", port);
    EXPECT_OK(c);
    if (!c) return j;
    j.client.emplace(std::move(*c));
    for (int i = 0; i < 500 && !(j.client->connected() && j.id != 0); ++i) {
        for (NetEvent& ev : server.poll()) {
            if (ev.type == NetEvent::Type::connected && j.id == 0) {
                j.id = ev.client;
            } else if (seen != nullptr) {
                seen->push_back(std::move(ev));
            }
        }
        for (const NetEvent& ev : j.client->poll()) {
            if (ev.type == NetEvent::Type::disconnected) return j;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return j;
}

// The end reason `client` is disconnected with (-1: never).
[[nodiscard]] std::int32_t end_reason(engine::net::NetServer& server,
                                      engine::net::NetClient& client) {
    for (int i = 0; i < 1000; ++i) {
        (void)server.poll();
        for (const NetEvent& ev : client.poll()) {
            if (ev.type == NetEvent::Type::disconnected) return ev.end_reason;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return -1;
}

constexpr std::int32_t code(engine::net::CloseReason r) { return static_cast<std::int32_t>(r); }

// A full server closes an unauthenticated squatter to let a newcomer in, and
// reports the squatter's departure to the session.
TEST(NetTransportAdmission, UnauthenticatedPeerIsEvictedForANewcomer) {
    engine::net::ServerConfig config;
    config.max_clients = 1;
    config.eviction_grace = 0.0F;
    auto server = quat::test::listen_on_free_port(config);
    ASSERT_OK(server);

    Joined squatter = join(*server, server->port());
    ASSERT_TRUE(squatter.client && squatter.client->connected());
    std::vector<NetEvent> seen;
    Joined player = join(*server, server->port(), &seen);
    ASSERT_TRUE(player.client && player.client->connected()) << "newcomer refused";
    EXPECT_EQ(end_reason(*server, *squatter.client), code(engine::net::CloseReason::evicted));
    bool reported = false;
    for (const NetEvent& ev : seen) {
        reported = reported ||
                   (ev.type == NetEvent::Type::disconnected && ev.client == squatter.id);
    }
    EXPECT_TRUE(reported) << "the session never heard the squatter left";
    EXPECT_EQ(server->connection_count(), 1U);
}

TEST(NetTransportAdmission, PerAddressCapAppliesWhenAsked) {
    engine::net::ServerConfig config;
    config.max_per_address = 1;
    config.limit_loopback = true;
    auto server = quat::test::listen_on_free_port(config);
    ASSERT_OK(server);

    Joined first = join(*server, server->port());
    ASSERT_TRUE(first.client && first.client->connected());
    auto second = engine::net::NetClient::connect("127.0.0.1", server->port());
    ASSERT_OK(second);
    EXPECT_EQ(end_reason(*server, *second), code(engine::net::CloseReason::address_limit));
    EXPECT_TRUE(first.client->connected());
}

TEST(NetTransportAdmission, FailedAuthenticationBacksTheAddressOff) {
    engine::net::ServerConfig config;
    config.failure_backoff = 60.0F;
    config.limit_loopback = true;
    auto server = quat::test::listen_on_free_port(config);
    ASSERT_OK(server);

    Joined guesser = join(*server, server->port());
    ASSERT_TRUE(guesser.client && guesser.client->connected());
    server->disconnect(guesser.id, engine::net::CloseReason::auth_failed);
    auto again = engine::net::NetClient::connect("127.0.0.1", server->port());
    ASSERT_OK(again);
    EXPECT_EQ(end_reason(*server, *again), code(engine::net::CloseReason::retry_later));
}

// #445: a peer that hangs up before it authenticates backs its address off
// too, so reconnecting cannot refresh a squatter's age.
TEST(NetTransportAdmission, HangingUpBeforeAuthenticatingBacksTheAddressOff) {
    engine::net::ServerConfig config;
    config.failure_backoff = 60.0F;
    config.limit_loopback = true;
    auto server = quat::test::listen_on_free_port(config);
    ASSERT_OK(server);

    {
        Joined quitter = join(*server, server->port());
        ASSERT_TRUE(quitter.client && quitter.client->connected());
    } // the client closes its connection here
    for (int i = 0; i < 500 && server->connection_count() != 0; ++i) {
        (void)server->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_EQ(server->connection_count(), 0U) << "the hang-up never arrived";
    auto again = engine::net::NetClient::connect("127.0.0.1", server->port());
    ASSERT_OK(again);
    EXPECT_EQ(end_reason(*server, *again), code(engine::net::CloseReason::retry_later));
}

} // namespace
