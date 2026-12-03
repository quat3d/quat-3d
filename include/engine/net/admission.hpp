#pragma once

// ConnectionAdmission: which incoming connections a host accepts (#75).
//
// The transport's connection cap counts handshaking peers, which is right,
// but one global pool alone lets a peer without a token fill it, idle until
// the auth deadline and reconnect at once, so legitimate players mostly get
// server_full. Admission adds three per-source limits, in the order a new
// connection meets them:
//
//   1. Backoff: an address whose connection was dropped for auth_failed or
//      auth_timeout is refused (retry_later) for failure_backoff seconds.
//   2. Per-address cap: at most max_per_address connections from one IPv4
//      address, in any state (address_limit).
//   3. Eviction instead of refusal: when every slot is taken, the oldest
//      unauthenticated connection that has had at least eviction_grace
//      seconds to authenticate is closed (evicted) to make room. Authenticated
//      peers are never evicted; with no candidate the newcomer gets
//      server_full. This is the SYN-cache idea (RFC 4987 §3.5: evict the
//      oldest half-open entry rather than refuse new ones): an honest peer
//      authenticates within a round trip, a squatter waits to be dropped.
//
// Loopback addresses (127.0.0.0/8) skip the per-address cap and the backoff
// unless limit_loopback is set: every local player shares 127.0.0.1, and a
// loopback-bound host is out of a remote attacker's reach anyway.
//
// Transport-free (times are seconds of any monotonic clock, connections an
// opaque key) so the policy is unit-testable with many source addresses;
// NetServer applies it to GameNetworkingSockets connections.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <unordered_map>

#include "engine/core/error.hpp"
#include "engine/net/transport.hpp"

namespace engine::net {

using ConnectionKey = std::uint32_t;

// Distinct source addresses whose backoff is remembered at once; past it the
// entry closest to expiring is forgotten first (the map stays bounded).
inline constexpr std::size_t max_backoff_entries = 4096;

class ConnectionAdmission {
public:
    ConnectionAdmission() = default;
    // `config` must pass validate(ServerConfig).
    explicit ConnectionAdmission(const ServerConfig& config);

    struct Decision {
        bool        admit = false;
        CloseReason refusal = CloseReason::none; // when !admit
        // When admitting needed room: the connection to close with
        // CloseReason::evicted (already forgotten here).
        std::optional<ConnectionKey> evict;
    };

    // A new connection from IPv4 `address` (host order) at time `now`. When
    // admitted it is tracked from here on.
    [[nodiscard]] Decision request(ConnectionKey key, std::uint32_t address, double now);
    // The peer proved its token: it is never evicted.
    void authenticated(ConnectionKey key);
    // The connection ended (either side). auth_failed / auth_timeout start
    // the address's backoff.
    void closed(ConnectionKey key, CloseReason reason, double now);

    [[nodiscard]] std::size_t count() const { return connections_.size(); }
    [[nodiscard]] std::size_t unauthenticated_count() const;
    [[nodiscard]] std::size_t backoff_count() const { return backoff_until_.size(); }

private:
    struct Connection {
        std::uint32_t address = 0;
        double        since = 0.0;
        bool          authenticated = false;
    };

    [[nodiscard]] bool limited(std::uint32_t address) const;
    void prune_backoff(double now);

    ServerConfig                                  config_;
    std::unordered_map<ConnectionKey, Connection> connections_;
    std::unordered_map<std::uint32_t, double>     backoff_until_;
};

} // namespace engine::net
