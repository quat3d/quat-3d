// Connection admission (#75, #445), transport-free: the per-address cap, the
// backoff after failed authentication or a pre-auth close, eviction of
// unauthenticated connections when full (in seconds and host polls), the
// loopback exemption and the IPv4-only peer key.

#include <array>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include "engine/net/admission.hpp"

namespace {

using engine::net::CloseReason;
using engine::net::ConnectionAdmission;
using engine::net::ServerConfig;

constexpr std::uint32_t addr(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
    return (a << 24U) | (b << 16U) | (c << 8U) | d;
}
constexpr std::uint32_t k_attacker = addr(203, 0, 113, 7);
constexpr std::uint32_t k_player = addr(198, 51, 100, 20);

[[nodiscard]] ServerConfig config(std::uint32_t max_clients) {
    ServerConfig c;
    c.bind = "0.0.0.0";
    c.max_clients = max_clients;
    c.max_pending = max_clients; // the pending cap is #523's tests' business
    c.max_per_address = 2;
    c.eviction_grace = 1.0F;
    c.failure_backoff = 2.0F;
    return c;
}

// The default pending cap (half of max_clients) on a host of 8.
[[nodiscard]] ServerConfig capped_config() {
    ServerConfig c = config(8);
    c.max_pending = 0;
    return c;
}

// Host polls starting at each of `times` (ConnectionAdmission::tick).
void polls(ConnectionAdmission& a, std::initializer_list<double> times) {
    for (const double t : times) a.tick(t);
}

// The scenario of #75: one address can't take more than its share of slots.
TEST(NetAdmission, OneAddressCannotFillThePool) {
    ConnectionAdmission a(config(8));
    EXPECT_TRUE(a.request(1, k_attacker, 0.0).admit);
    EXPECT_TRUE(a.request(2, k_attacker, 0.0).admit);
    const auto third = a.request(3, k_attacker, 0.0);
    EXPECT_FALSE(third.admit);
    EXPECT_EQ(third.refusal, CloseReason::address_limit);
    EXPECT_TRUE(a.request(4, k_player, 0.0).admit) << "other addresses still get in";
    a.closed(1, CloseReason::none, 0.5);
    EXPECT_TRUE(a.request(5, k_attacker, 0.5).admit) << "a slot it gave back is usable again";
}

// Squatters spread over many addresses fill the pool; a newcomer evicts the
// oldest unauthenticated one past its grace period, never an authenticated
// peer and never one still inside its grace.
TEST(NetAdmission, FullPoolEvictsTheOldestUnauthenticated) {
    ConnectionAdmission a(config(3));
    polls(a, {0.0});
    ASSERT_TRUE(a.request(1, addr(10, 0, 0, 1), 0.0).admit);
    ASSERT_TRUE(a.request(2, addr(10, 0, 0, 2), 0.2).admit);
    ASSERT_TRUE(a.request(3, addr(10, 0, 0, 3), 0.4).admit);
    a.authenticated(1); // the oldest is a real player

    const auto early = a.request(4, k_player, 0.5);
    EXPECT_FALSE(early.admit) << "nobody is past the grace period yet";
    EXPECT_EQ(early.refusal, CloseReason::server_full);

    polls(a, {1.3, 1.5}); // the poll at 1.3 ran after 2's grace (0.2 + 1)
    const auto later = a.request(5, k_player, 1.5);
    ASSERT_TRUE(later.admit);
    ASSERT_TRUE(later.evict.has_value());
    EXPECT_EQ(*later.evict, 2U) << "oldest unauthenticated, not the authenticated peer";
    EXPECT_EQ(a.count(), 3U);
    EXPECT_EQ(a.unauthenticated_count(), 2U);

    a.authenticated(3);
    a.authenticated(5);
    polls(a, {9.0, 10.0});
    const auto full = a.request(6, addr(10, 0, 0, 9), 10.0);
    EXPECT_FALSE(full.admit) << "authenticated peers are never evicted";
    EXPECT_EQ(full.refusal, CloseReason::server_full);
}

TEST(NetAdmission, FailedAuthenticationBacksTheAddressOff) {
    ConnectionAdmission a(config(8));
    ASSERT_TRUE(a.request(1, k_attacker, 0.0).admit);
    a.closed(1, CloseReason::auth_timeout, 5.0);
    const auto again = a.request(2, k_attacker, 5.5);
    EXPECT_FALSE(again.admit);
    EXPECT_EQ(again.refusal, CloseReason::retry_later);
    EXPECT_TRUE(a.request(3, k_player, 5.5).admit) << "only that address is backed off";
    EXPECT_TRUE(a.request(4, k_attacker, 7.0).admit) << "the backoff expires";

    a.closed(4, CloseReason::auth_failed, 8.0);
    EXPECT_EQ(a.request(5, k_attacker, 8.1).refusal, CloseReason::retry_later);
    a.closed(3, CloseReason::kicked, 8.1);
    EXPECT_TRUE(a.request(6, k_player, 8.2).admit) << "other reasons start no backoff";
}

// #445: a peer that closes its own connection before authenticating backs
// its address off, so an attacker cannot keep reopening connections to stay
// younger than an honest newcomer (which would then be the one evicted).
TEST(NetAdmission, ClosingBeforeAuthenticatingBacksTheAddressOff) {
    ConnectionAdmission a(config(8));
    ASSERT_TRUE(a.request(1, k_attacker, 0.0).admit);
    a.closed_by_peer(1, 0.5);
    const auto again = a.request(2, k_attacker, 0.6);
    EXPECT_FALSE(again.admit);
    EXPECT_EQ(again.refusal, CloseReason::retry_later);
    EXPECT_TRUE(a.request(3, k_attacker, 2.6).admit) << "the backoff expires";

    ASSERT_TRUE(a.request(4, k_player, 3.0).admit);
    a.authenticated(4);
    a.closed_by_peer(4, 3.5);
    EXPECT_TRUE(a.request(5, k_player, 3.6).admit) << "an authenticated player may leave freely";
}

// The recycling half of #445: a peer that hangs up and reopens is refused
// until its backoff ends, so its new connection cannot be admitted younger
// than the honest newcomer. (What stops a rotation over *other* addresses
// is the origin below, #477.)
TEST(NetAdmission, BackoffRefusesARecycledConnection) {
    const std::uint32_t a1 = addr(203, 0, 113, 1);
    ConnectionAdmission a(config(4));
    polls(a, {0.0});
    ASSERT_TRUE(a.request(1, a1, 0.0).admit);
    ASSERT_TRUE(a.request(2, a1, 0.0).admit);
    polls(a, {0.5, 1.0, 1.5});
    a.closed_by_peer(1, 1.5);
    EXPECT_EQ(a.request(3, a1, 1.5).refusal, CloseReason::retry_later);
    ASSERT_TRUE(a.request(4, k_player, 1.6).admit) << "the freed slot goes to the player";
}

// #477: an address that hung up before authenticating and returns after its
// backoff keeps the age of its first connection, so recycling does not make
// it look young. Pool of 3: the honest peer H (still unauthenticated), a
// squatter X, and the returning address A.
TEST(NetAdmission, ReturningAddressInheritsItsAge) {
    const std::uint32_t squatter = addr(203, 0, 113, 9);
    const auto run = [&](double returns_at, double newcomer_at) {
        ConnectionAdmission a(config(3));
        polls(a, {0.0});
        EXPECT_TRUE(a.request(1, k_attacker, 0.0).admit);
        polls(a, {0.5});
        EXPECT_TRUE(a.request(2, k_player, 0.5).admit); // H: slow to authenticate
        polls(a, {0.6});
        a.closed_by_peer(1, 0.6); // the backoff ends at 2.6
        EXPECT_TRUE(a.request(3, squatter, 0.7).admit);
        polls(a, {returns_at});
        EXPECT_TRUE(a.request(4, k_attacker, returns_at).admit) << "the backoff is over";
        polls(a, {newcomer_at - 0.01, newcomer_at});
        const auto next = a.request(5, addr(198, 51, 100, 21), newcomer_at);
        EXPECT_TRUE(next.admit);
        return next.evict;
    };
    // Back at 2.7, evicted at 2.8: A's origin is 0.0, older than H (0.5).
    EXPECT_EQ(run(2.7, 2.8), std::optional<std::uint32_t>(4U)) << "the returning address is the victim";
    // Forgotten after address_memory_factor backoffs (16 s): a fresh address.
    EXPECT_EQ(run(20.0, 20.1), std::optional<std::uint32_t>(2U)) << "H is the oldest again";
}

// The origin only counts once a poll ran after admission: a connection from a
// remembered address whose hello is still in flight is not evicted before the
// host has polled since it arrived. The origin alone would allow it here (the
// previous poll began 2.8 s after it), so only the since-admission clause
// refuses.
TEST(NetAdmission, InheritedAgeStillWaitsForAPollAfterAdmission) {
    ConnectionAdmission a(config(2));
    polls(a, {0.0});
    ASSERT_TRUE(a.request(1, k_attacker, 0.0).admit);
    polls(a, {0.1});
    a.closed_by_peer(1, 0.1); // backoff until 2.1; the origin is 0.0
    polls(a, {2.8, 2.9});     // the previous poll (2.8) began before the reconnect
    ASSERT_TRUE(a.request(2, k_attacker, 3.0).admit);
    ASSERT_TRUE(a.request(3, k_player, 3.0).admit);
    EXPECT_EQ(a.request(4, addr(198, 51, 100, 21), 3.0).refusal, CloseReason::server_full)
        << "no whole poll has run since they were admitted";
    // Once one has, the returning address is the oldest and goes first.
    polls(a, {3.1, 3.2});
    const auto later = a.request(5, addr(198, 51, 100, 21), 3.2);
    ASSERT_TRUE(later.admit);
    EXPECT_EQ(later.evict, std::optional<std::uint32_t>(2U));
}

// A peer that authenticates is proven: its address inherits nothing.
TEST(NetAdmission, AuthenticatingForgetsTheAddressHistory) {
    ConnectionAdmission a(config(4));
    polls(a, {0.0});
    ASSERT_TRUE(a.request(1, k_player, 0.0).admit);
    a.closed_by_peer(1, 0.5); // a flaky first attempt
    EXPECT_EQ(a.backoff_count(), 1U);
    ASSERT_TRUE(a.request(2, k_player, 3.0).admit);
    a.authenticated(2);
    EXPECT_EQ(a.backoff_count(), 0U);
}

// #445: grace is host-observed. A peer becomes evictable only once a whole
// poll (callbacks, then every queued message read) ran after its grace
// expired, so a host hitch never evicts a peer whose hello waits behind it,
// whether the hitch follows the admitting poll or comes polls later (a WAN
// hello arrives at least one round trip after the connection).
TEST(NetAdmission, HostHitchDoesNotEvictPeersAwaitingTheirHello) {
    for (const bool later_hitch : {false, true}) {
        SCOPED_TRACE(later_hitch ? "hitch after a normal poll" : "hitch after the admitting poll");
        ConnectionAdmission a(config(1));
        polls(a, {0.0});
        ASSERT_TRUE(a.request(1, k_player, 0.0).admit);
        if (later_hitch) polls(a, {0.016, 0.033}); // the hello is still in flight
        // The host stalls for 10 s; the next poll admits a newcomer first.
        polls(a, {10.0});
        const auto during = a.request(2, k_attacker, 10.0);
        EXPECT_FALSE(during.admit) << "the queued hello has not been read yet";
        EXPECT_EQ(during.refusal, CloseReason::server_full);
        // That poll read every queued message: a peer still unauthenticated
        // at the next one had its chance.
        polls(a, {10.016});
        const auto after = a.request(3, k_attacker, 10.016);
        ASSERT_TRUE(after.admit);
        EXPECT_EQ(after.evict, std::optional<std::uint32_t>(1U));
    }
}

// Without polls, grace never runs out (a host that is not polling reads no
// hellos either).
TEST(NetAdmission, NothingIsEvictedBeforeTheHostPolls) {
    ConnectionAdmission a(config(1));
    ASSERT_TRUE(a.request(1, k_player, 0.0).admit);
    EXPECT_EQ(a.request(2, k_attacker, 100.0).refusal, CloseReason::server_full);
}

TEST(NetAdmission, OnlyIpv4PeersHaveAnAdmissionKey) {
    std::array<std::uint8_t, 16> mapped{};
    mapped[10] = 0xFF;
    mapped[11] = 0xFF;
    mapped[12] = 203;
    mapped[13] = 0;
    mapped[14] = 113;
    mapped[15] = 7;
    EXPECT_EQ(engine::net::ipv4_of_peer(mapped), std::optional<std::uint32_t>(k_attacker));

    std::array<std::uint8_t, 16> v6{};
    v6[0] = 0x20;
    v6[1] = 0x01;
    v6[2] = 0x0D;
    v6[3] = 0xB8;
    v6[15] = 1;
    EXPECT_FALSE(engine::net::ipv4_of_peer(v6).has_value()) << "2001:db8::1 has no IPv4 key";

    std::array<std::uint8_t, 16> unspecified{};
    EXPECT_FALSE(engine::net::ipv4_of_peer(unspecified).has_value()) << "::";
    std::array<std::uint8_t, 16> compat = mapped;
    compat[10] = 0;
    compat[11] = 0;
    EXPECT_FALSE(engine::net::ipv4_of_peer(compat).has_value()) << "IPv4-compatible ::a.b.c.d";
}

TEST(NetAdmission, LoopbackExemptionOnAPublicBindIsAnnounced) {
    ServerConfig c;
    EXPECT_FALSE(engine::net::loopback_exemption_warning(c).has_value()) << "loopback bind";
    c.bind = "0.0.0.0";
    const auto note = engine::net::loopback_exemption_warning(c);
    ASSERT_TRUE(note.has_value());
    EXPECT_NE(note->find("QUAT_NET_LIMIT_LOOPBACK"), std::string::npos) << *note;
    c.limit_loopback = true;
    EXPECT_FALSE(engine::net::loopback_exemption_warning(c).has_value()) << "loopback limited";
}

TEST(NetAdmission, BackoffMemoryIsBounded) {
    ConnectionAdmission a(config(8));
    for (std::uint32_t i = 0; i < engine::net::max_backoff_entries + 100; ++i) {
        ASSERT_TRUE(a.request(i, addr(10, 0, 0, 0) + i, 0.0).admit);
        a.closed(i, CloseReason::auth_failed, 0.0);
    }
    EXPECT_EQ(a.backoff_count(), engine::net::max_backoff_entries);
    (void)a.request(999999, k_player, 100.0); // expired entries are pruned
    EXPECT_EQ(a.backoff_count(), 0U);
}

// Every local player shares 127.0.0.1: loopback skips the per-address cap and
// the backoff unless limit_loopback asks for them. Eviction still applies.
TEST(NetAdmission, LoopbackIsExemptUnlessAsked) {
    const std::uint32_t local = addr(127, 0, 0, 1);
    ConnectionAdmission a(config(8));
    for (std::uint32_t i = 0; i < 5; ++i) EXPECT_TRUE(a.request(i, local, 0.0).admit);
    a.closed(0, CloseReason::auth_failed, 0.0);
    EXPECT_TRUE(a.request(10, local, 0.1).admit);

    ServerConfig strict = config(8);
    strict.limit_loopback = true;
    ConnectionAdmission b(strict);
    EXPECT_TRUE(b.request(1, local, 0.0).admit);
    EXPECT_TRUE(b.request(2, local, 0.0).admit);
    EXPECT_EQ(b.request(3, local, 0.0).refusal, CloseReason::address_limit);
}

TEST(NetAdmission, ConfigIsValidated) {
    ServerConfig c;
    c.port = 24000;
    EXPECT_TRUE(engine::net::validate(c).has_value());
    c.max_per_address = 0;
    EXPECT_FALSE(engine::net::validate(c).has_value());
    c = ServerConfig{};
    c.port = 24000;
    c.eviction_grace = -1.0F;
    EXPECT_FALSE(engine::net::validate(c).has_value());
    c = ServerConfig{};
    c.port = 24000;
    c.failure_backoff = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(engine::net::validate(c).has_value());
}

TEST(NetAdmission, NewCloseReasonsHaveNames) {
    for (const CloseReason r : {CloseReason::address_limit, CloseReason::retry_later,
                                CloseReason::evicted, CloseReason::unsupported_address}) {
        EXPECT_EQ(engine::net::close_reason_name(static_cast<std::int32_t>(r)).find("transport"),
                  std::string::npos);
    }
}

} // namespace

// #523: with the 30 s auth deadline, idle half-open peers sit in slots while
// the host is not full. The pending cap (default half of max_clients) keeps
// room for authenticated players.
TEST(NetAdmission, PendingCapDefaultsToHalfOfMaxClients) {
    ServerConfig c;
    c.max_clients = 8;
    EXPECT_EQ(engine::net::effective_max_pending(c), 4U);
    c.max_clients = 1;
    EXPECT_EQ(engine::net::effective_max_pending(c), 1U) << "at least one";
    c.max_pending = 3;
    EXPECT_EQ(engine::net::effective_max_pending(c), 3U) << "explicit value wins";
}

TEST(NetAdmission, NewcomerOverThePendingCapIsRefusedWhileEveryoneIsInGrace) {
    ConnectionAdmission a(capped_config()); // cap 4
    for (std::uint32_t i = 1; i <= 4; ++i) EXPECT_TRUE(a.request(i, addr(10, 0, 0, i), 0.0).admit);
    polls(a, {0.0, 0.2});
    const auto fifth = a.request(5, k_player, 0.3);
    EXPECT_FALSE(fifth.admit) << "4 of 8 slots free, but 4 are pending";
    EXPECT_EQ(fifth.refusal, CloseReason::server_full);
    EXPECT_FALSE(fifth.evict.has_value());
    EXPECT_EQ(a.count(), 4U);
}

TEST(NetAdmission, NewcomerOverThePendingCapEvictsTheOldestPastGrace) {
    ConnectionAdmission a(capped_config()); // cap 4, grace 1 s
    EXPECT_TRUE(a.request(1, addr(10, 0, 0, 1), 0.0).admit);
    EXPECT_TRUE(a.request(2, addr(10, 0, 0, 2), 0.1).admit);
    EXPECT_TRUE(a.request(3, addr(10, 0, 0, 3), 0.2).admit);
    EXPECT_TRUE(a.request(4, addr(10, 0, 0, 4), 0.3).admit);
    a.authenticated(1); // a player is never the victim
    EXPECT_TRUE(a.request(5, addr(10, 0, 0, 5), 0.4).admit) << "3 pending: under the cap";
    polls(a, {1.5, 1.6});
    const auto d = a.request(6, k_player, 1.7);
    ASSERT_TRUE(d.admit) << "pending is 4 (2, 3, 4, 5): over the cap, so 2 makes room";
    ASSERT_TRUE(d.evict.has_value());
    EXPECT_EQ(*d.evict, 2U) << "the oldest unauthenticated connection past grace";
    EXPECT_EQ(a.count(), 5U) << "the host was not full: one out, one in";
}

TEST(NetAdmission, AuthenticatedPlayersDoNotCountAgainstThePendingCap) {
    ConnectionAdmission a(capped_config());
    for (std::uint32_t i = 1; i <= 4; ++i) {
        EXPECT_TRUE(a.request(i, addr(10, 0, 0, i), 0.0).admit);
        a.authenticated(i);
    }
    for (std::uint32_t i = 5; i <= 8; ++i) EXPECT_TRUE(a.request(i, addr(10, 0, 1, i), 0.0).admit);
    EXPECT_EQ(a.unauthenticated_count(), 4U);
}
