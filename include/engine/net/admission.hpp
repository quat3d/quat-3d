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
//      auth_timeout, or closed by the peer before it authenticated, is
//      refused (retry_later) for failure_backoff seconds. Counting the
//      peer's own pre-auth closes stops reconnect churn (#445): without it an
//      attacker with a few addresses could keep reopening its connections so
//      that every one stays younger than an honest newcomer, which would
//      then be the eviction victim.
//   2. Per-address cap: at most max_per_address connections from one IPv4
//      address, in any state (address_limit).
//   3. Pending cap (#523): at most effective_max_pending() unauthenticated
//      connections at once, so the long auth deadline cannot let idle
//      half-open peers fill the host while it is not yet full. Over the cap
//      the newcomer is handled like case 4: it evicts the oldest
//      unauthenticated connection past its grace, else is refused.
//   4. Eviction instead of refusal: when every slot is taken, the oldest
//      unauthenticated connection whose grace has run out is closed
//      (evicted) to make room. Grace is measured in host-observed time
//      (#445): a connection is eligible only once the *previous* host poll
//      began at least eviction_grace seconds after it was admitted, so at
//      least one full poll (callbacks, then every queued message read and
//      handled) ran after its grace expired. A host hitch (level load,
//      breakpoint) at any point therefore cannot evict a peer whose hello is
//      queued behind it: the first poll after the hitch drains the hello
//      before anyone it admitted becomes eligible. Authenticated
//      peers are never evicted; with no candidate the newcomer gets
//      server_full. This is the SYN-cache idea (RFC 4987 §3.5: evict the
//      oldest half-open entry rather than refuse new ones): an honest peer
//      authenticates within a round trip, a squatter waits to be dropped.
//
// An address's age survives its own reconnects (#477). Backing an address off
// remembers when its earliest connection of the run was admitted (its
// "origin"), for address_memory_factor times the backoff. A connection that
// address opens after the backoff inherits the origin: eviction orders by
// it, and once a poll has read what the connection sent it may be evicted
// when the origin's grace has run out, though its own has not. So recycling
// connections does not make an address look young. A squatter that hangs up
// all its connections at once and reopens from other addresses wins one
// round (an honest peer slower than the grace is the victim, the SYN-cache
// tradeoff) but cannot reuse those addresses until the memory ends: sustaining
// the attack takes about address_memory_factor times as many addresses as a
// backoff alone (8 rounds of fresh ones: 2 s backoff, 16 s memory). An address
// whose peer authenticated is forgotten (a squatter holding a valid token can
// reset its age, at the price of an authenticated slot that cannot be evicted
// anyway). Backoff 0 turns all of this off.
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
#include <limits>
#include <optional>
#include <span>
#include <unordered_map>

#include "engine/core/error.hpp"
#include "engine/net/transport.hpp"

namespace engine::net {

using ConnectionKey = std::uint32_t;

// Distinct source addresses whose backoff is remembered at once; past it the
// entry closest to expiring is forgotten first (the map stays bounded).
inline constexpr std::size_t max_backoff_entries = 4096;
// An address's origin (see above) is remembered this many backoffs after its
// last pre-authentication hang-up.
inline constexpr double address_memory_factor = 8.0;

// The IPv4 address (host order) of a peer whose 16-byte address is IPv4 or
// IPv4-mapped IPv6 (::ffff:a.b.c.d, how GameNetworkingSockets stores IPv4);
// nullopt for any other IPv6 address. The host's socket is IPv4-only, but a
// non-IPv4 peer is refused explicitly (CloseReason::unsupported_address)
// rather than sharing one admission bucket, so enabling dual-stack later
// cannot silently pool every IPv6 peer under address 0 (#445). Keying IPv6
// on its /64 prefix is the work to do if IPv6 is ever accepted.
[[nodiscard]] std::optional<std::uint32_t>
ipv4_of_peer(std::span<const std::uint8_t, 16> ipv6_bytes);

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

    // One host poll began at `now` (NetServer::poll, before callbacks run).
    void tick(double now) {
        previous_poll_ = last_poll_;
        last_poll_ = now;
    }

    // A new connection from IPv4 `address` (host order) at time `now`. When
    // admitted it is tracked from here on.
    [[nodiscard]] Decision request(ConnectionKey key, std::uint32_t address, double now);
    // The peer proved its token: it is never evicted.
    void authenticated(ConnectionKey key);
    // The connection ended (either side). auth_failed / auth_timeout start
    // the address's backoff.
    void closed(ConnectionKey key, CloseReason reason, double now);
    // The peer closed the connection, or it failed on the network. Before
    // authentication this starts the address's backoff, like auth_failed.
    void closed_by_peer(ConnectionKey key, double now);

    [[nodiscard]] std::size_t count() const { return connections_.size(); }
    [[nodiscard]] std::size_t unauthenticated_count() const;
    // Addresses remembered (backing off now, or only their origin).
    [[nodiscard]] std::size_t backoff_count() const { return backoff_.size(); }

private:
    struct Connection {
        std::uint32_t address = 0;
        double        since = 0.0;
        // When this address's connections began: `since`, or earlier when
        // the address was remembered (#477).
        double        origin = 0.0;
        bool          authenticated = false;
    };
    struct Backoff {
        double until = 0.0;        // refused until
        double origin = 0.0;       // earliest admission remembered
        double remember_until = 0.0;
    };

    [[nodiscard]] bool limited(std::uint32_t address) const;
    // The oldest unauthenticated connection past its eviction grace
    // (connections_.end(): none).
    [[nodiscard]] std::unordered_map<ConnectionKey, Connection>::const_iterator
    oldest_evictable() const;
    void prune_backoff(double now);
    void back_off(std::uint32_t address, double origin, double now);
    // Whether `c` may be evicted now (see eviction in the header comment).
    [[nodiscard]] bool evictable(const Connection& c) const;

    ServerConfig                                  config_;
    std::unordered_map<ConnectionKey, Connection> connections_;
    std::unordered_map<std::uint32_t, Backoff>    backoff_;
    // Start times of the last two polls; before any, nothing is eligible.
    double                                        last_poll_ = -std::numeric_limits<double>::infinity();
    double                                        previous_poll_ = -std::numeric_limits<double>::infinity();
};

} // namespace engine::net
