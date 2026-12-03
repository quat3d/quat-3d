#pragma once

// A GameNetworkingSockets server and client connected over 127.0.0.1, for the
// transport and replication tests.
//
// Ports (#484): GameNetworkingSockets cannot listen on an OS-chosen port 0,
// and fixed per-process ports collide when test processes run in parallel
// (ctest -j). Every test server therefore listens through on_free_port(): a
// random port per attempt, retried only when that port is taken. The listen
// is the bind, so there is no probe-then-bind race.

#include <chrono>
#include <cstdint>
#include <expected>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>

#include "engine/core/error.hpp"
#include "engine/net/transport.hpp"

namespace quat::test {

// Test ports are drawn from [20000, 32768): below the ephemeral ranges the
// OS hands out to client sockets (Linux 32768+, Windows and macOS 49152+).
inline constexpr std::uint16_t k_first_test_port = 20000;
inline constexpr std::uint16_t k_last_test_port = 32767;
inline constexpr int           k_port_attempts = 64;

[[nodiscard]] inline std::uint16_t random_test_port() {
    static std::mt19937 engine{std::random_device{}()};
    std::uniform_int_distribution<int> pick(k_first_test_port, k_last_test_port);
    return static_cast<std::uint16_t>(pick(engine));
}

// Whether a listen failed because its port is taken or excluded: the socket
// could not be created (GameNetworkingSockets reports no errno, so the kind
// is the whole answer; #488). Windows excluded port ranges (WSAEACCES) land
// here too, and retrying elsewhere is right for them as well.
[[nodiscard]] inline bool port_taken(const engine::net::ListenError& error) {
    return error.kind == engine::net::ListenFailure::socket_failed;
}

// Calls `listen(port)` on random free ports until it succeeds, fails for
// another reason, or k_port_attempts ports were taken (the error then says
// so, so the failure does not read as one unlucky port).
template <typename Listen>
[[nodiscard]] auto on_free_port(Listen&& listen) {
    auto result = listen(random_test_port());
    for (int attempt = 1; attempt < k_port_attempts && !result && port_taken(result.error());
         ++attempt) {
        result = listen(random_test_port());
    }
    if (!result && port_taken(result.error())) {
        result.error().message = "net: " + std::to_string(k_port_attempts) + " random ports in [" +
                                 std::to_string(k_first_test_port) + ", " +
                                 std::to_string(k_last_test_port + 1) + ") were all taken; last: " +
                                 result.error().message;
    }
    return result;
}

// A server for `config` on a free port; config.port is set to it.
[[nodiscard]] inline std::expected<engine::net::NetServer, engine::net::ListenError>
listen_on_free_port(engine::net::ServerConfig& config) {
    return on_free_port([&config](std::uint16_t port) {
        config.port = port;
        return engine::net::NetServer::listen(config);
    });
}

struct LoopbackPair {
    std::optional<engine::net::NetServer> server;
    std::optional<engine::net::NetClient> client;
    engine::net::ClientId                 id = engine::net::invalid_client; // server side

    // Starts listening on a fresh port and begins connecting the client.
    [[nodiscard]] std::expected<void, engine::core::Error> open() {
        engine::net::ServerConfig config;
        auto s = listen_on_free_port(config);
        if (!s) return std::unexpected(s.error());
        server.emplace(std::move(*s));
        auto c = engine::net::NetClient::connect("127.0.0.1", server->port());
        if (!c) return std::unexpected(c.error());
        client.emplace(std::move(*c));
        return {};
    }

    // Pumps both ends until the (encrypted, a few round trips) handshake
    // completes on both sides; false if it never does.
    [[nodiscard]] bool handshake() {
        bool server_saw_connect = false;
        for (int i = 0; i < 500 && !(server_saw_connect && client->connected()); ++i) {
            for (const engine::net::NetEvent& ev : server->poll()) {
                if (ev.type == engine::net::NetEvent::Type::connected) {
                    server_saw_connect = true;
                    id = ev.client;
                }
            }
            (void)client->poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return server_saw_connect && client->connected();
    }
};

} // namespace quat::test
