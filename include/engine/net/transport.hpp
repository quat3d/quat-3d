#pragma once

// Network transport (Phase 14, Slice 14.1) — GameNetworkingSockets wrapper.
//
// Client/server over GNS's encrypted, connection-oriented UDP. Both ends are
// poll-driven: call poll() once per frame to pump callbacks and drain received
// messages/events — no background threads touch engine state. Messages are
// opaque byte spans on two delivery classes: reliable (ordered, resent) and
// unreliable (latest-wins state snapshots). GNS itself is an implementation
// detail (PIMPL); the library is initialised on first use and torn down with
// the last endpoint.
//
// Host hardening (S2, #68): the server binds loopback unless told otherwise
// (ServerConfig::bind) and refuses connections beyond ServerConfig::max_clients
// with CloseReason::server_full. Per-address limits, a backoff after failed
// authentication and eviction of unauthenticated peers when full (#75) are
// admission.hpp's. Authentication itself, ownership and rate limits sit one
// layer up (host_access.hpp): the session reports authenticated peers back
// with NetServer::mark_authenticated.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::net {

using ClientId = std::uint32_t;
inline constexpr ClientId invalid_client = 0;

// GNS's per-message send limit (k_cbMaxSteamNetworkingSocketsMessageSizeSend);
// larger messages are refused. Unreliable messages above the path MTU
// (~1200 B) are fragmented and lost whole if any fragment drops, so
// latency-sensitive streams stay well under it (see replication.hpp).
inline constexpr std::size_t max_message_bytes = 512U * 1024U;

// Why the engine closed a connection: sent to the peer with the close (GNS's
// application range, 1000-1999) and reported in the peer's disconnected event.
enum class CloseReason : std::int32_t {
    none = 0,
    server_full = 1001,  // ServerConfig::max_clients reached
    auth_failed = 1002,  // first message not a valid hello, or wrong token
    auth_timeout = 1003, // no hello within AccessConfig::auth_timeout
    rate_limited = 1004, // over AccessConfig's per-peer message / byte rate
    kicked = 1005,       // dropped by the host (NetServer::disconnect default)
    shutdown = 1006,     // the other endpoint was destroyed
    address_limit = 1007, // ServerConfig::max_per_address from this address
    retry_later = 1008,   // the address failed authentication moments ago
    evicted = 1009,       // unauthenticated, closed to make room when full
    unsupported_address = 1010, // not an IPv4 peer (admission.hpp ipv4_of_peer)
};

// Readable name of a disconnected event's end_reason: engine reasons by name,
// GNS's own codes (timeouts, ...) as "transport end code <n>".
[[nodiscard]] std::string close_reason_name(std::int32_t end_reason);

struct NetEvent {
    enum class Type : std::uint8_t { connected, disconnected, message };
    Type                      type = Type::message;
    ClientId                  client = invalid_client; // server side: who
    std::vector<std::uint8_t> payload;                 // message events only
    bool                      reliable = false;        // message events: sent reliably
    // Client side, disconnected events: why the connection ended (a
    // CloseReason when the host closed it, else a GNS end code; 0 = unknown).
    std::int32_t end_reason = 0;
};

// Dotted-quad IPv4 ("a.b.c.d", decimal, each 0-255) or "localhost", as a
// host-order address; nullopt for anything else.
[[nodiscard]] std::optional<std::uint32_t> parse_ipv4(std::string_view text);

inline constexpr std::string_view loopback_address = "127.0.0.1";
inline constexpr std::uint32_t    default_max_clients = 8;

struct ServerConfig {
    // 1-65535 (GameNetworkingSockets cannot listen on an OS-chosen port 0).
    std::uint16_t port = 0;
    // IPv4 address to listen on. Loopback (local play only) by default;
    // "0.0.0.0" listens on every interface and has to be asked for.
    std::string bind = std::string(loopback_address);
    // Connections held at once, handshaking ones included; further ones are
    // refused with CloseReason::server_full. At least 1.
    std::uint32_t max_clients = default_max_clients;
    // Admission (#75, admission.hpp). Connections from one IPv4 address, in
    // any state; further ones are refused with CloseReason::address_limit.
    std::uint32_t max_per_address = 4;
    // Connections that have not authenticated yet, at most, so idle half-open
    // peers (which the long AccessConfig::auth_timeout lets sit) cannot take
    // every slot while the host is not full. A newcomer over the cap evicts
    // the oldest pending connection past its grace, like a full host, or is
    // refused with server_full. 0: half of max_clients (at least 1).
    std::uint32_t max_pending = 0;
    // Seconds an unauthenticated connection is safe from eviction (it must
    // also have been through admission.hpp's eviction_min_polls host polls).
    // 2 s leaves a lossy or high-latency link (RTT ~600 ms, one lost
    // handshake packet) room to finish the handshake and send its hello.
    float eviction_grace = 2.0F;
    // Seconds an address is refused (CloseReason::retry_later) after one of
    // its connections was dropped for auth_failed / auth_timeout or closed
    // by the peer before authenticating; 0: off.
    float failure_backoff = 2.0F;
    // Apply max_per_address and failure_backoff to 127.0.0.0/8 too (tests;
    // local players all share 127.0.0.1).
    bool limit_loopback = false;
};

// The pending-connection cap in effect: max_pending, or half of max_clients
// (at least 1) when it is 0.
[[nodiscard]] std::uint32_t effective_max_pending(const ServerConfig& config);

// Bind address parses, port is 1-65535 (GameNetworkingSockets cannot listen
// on an OS-chosen port 0), max_clients and max_per_address >= 1, finite
// non-negative eviction_grace and failure_backoff.
[[nodiscard]] std::expected<void, core::Error> validate(const ServerConfig& config);

// A host bound beyond loopback still exempts 127.0.0.0/8 from the
// per-address limits unless limit_loopback is set. Behind a local UDP relay
// or tunnel every remote peer arrives as 127.0.0.1, which turns those limits
// off silently (#445). The warning to log at listen time, or nullopt when
// the bind is loopback or loopback is limited.
[[nodiscard]] std::optional<std::string> loopback_exemption_warning(const ServerConfig& config);

// Why a listen failed, so callers branch on it instead of on message text
// (#488).
enum class ListenFailure : std::uint8_t {
    invalid_config, // validate() refused the config, or the transport could not start
    // GameNetworkingSockets could not create the listen socket. It reports no
    // errno, so "port in use", "port in an excluded range" (Windows,
    // WSAEACCES) and "no such interface" look the same; a retry on another
    // port is the right answer to the first two.
    socket_failed,
};

struct ListenError {
    ListenFailure kind = ListenFailure::invalid_config;
    std::string   message;

    // Where only the text matters (logs, core::Error results).
    operator core::Error() const { return core::Error{message}; } // NOLINT(google-explicit-constructor)
};

class NetServer {
public:
    // 127.0.0.1:`port` with the default connection cap.
    [[nodiscard]] static std::expected<NetServer, ListenError> listen(std::uint16_t port);
    [[nodiscard]] static std::expected<NetServer, ListenError> listen(const ServerConfig& config);

    NetServer();
    NetServer(NetServer&&) noexcept;
    NetServer& operator=(NetServer&&) noexcept;
    NetServer(const NetServer&) = delete;
    NetServer& operator=(const NetServer&) = delete;
    ~NetServer();

    [[nodiscard]] bool valid() const;

    // Pump callbacks and drain everything that arrived since the last call.
    [[nodiscard]] std::vector<NetEvent> poll();

    // Messages up to max_message_bytes. send() is false when the client is
    // unknown or GNS refused the message (oversized, send queue full, closed
    // connection); broadcast() / send_to() are false if any connection
    // refused it.
    [[nodiscard]] bool send(ClientId client, std::span<const std::uint8_t> bytes, bool reliable);
    [[nodiscard]] bool broadcast(std::span<const std::uint8_t> bytes, bool reliable);
    [[nodiscard]] bool send_to(std::span<const ClientId> clients,
                               std::span<const std::uint8_t> bytes, bool reliable);

    // Close the connection and tell the peer why. No disconnected event
    // follows for a client closed this way. auth_failed / auth_timeout start
    // the peer address's backoff (ServerConfig::failure_backoff).
    void disconnect(ClientId client, CloseReason reason = CloseReason::kicked);

    // The client proved its token (HostAccess): it is never evicted to make
    // room for a new connection. Unknown clients are ignored.
    void mark_authenticated(ClientId client);

    // Connections held now (handshaking + connected), as max_clients counts.
    // A connection evicted for a newcomer (CloseReason::evicted) that had
    // finished its handshake is reported by poll() as a disconnected event.
    [[nodiscard]] std::size_t connection_count() const;

    // The port the server listens on, read from the listen socket; 0 when
    // invalid.
    [[nodiscard]] std::uint16_t port() const;

    struct Impl; // PIMPL; public name so the .cpp's callback router can refer to it

private:
    std::unique_ptr<Impl> impl_;
};

class NetClient {
public:
    // Begins connecting; the connected event arrives via poll().
    [[nodiscard]] static std::expected<NetClient, core::Error> connect(const std::string& host,
                                                                       std::uint16_t port);

    NetClient();
    NetClient(NetClient&&) noexcept;
    NetClient& operator=(NetClient&&) noexcept;
    NetClient(const NetClient&) = delete;
    NetClient& operator=(const NetClient&) = delete;
    ~NetClient();

    [[nodiscard]] bool valid() const;
    [[nodiscard]] bool connected() const;

    [[nodiscard]] std::vector<NetEvent> poll();
    // False when not connected or GNS refused the message (see NetServer::send).
    [[nodiscard]] bool send(std::span<const std::uint8_t> bytes, bool reliable);

    struct Impl; // PIMPL; public name so the .cpp's callback router can refer to it

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace engine::net
