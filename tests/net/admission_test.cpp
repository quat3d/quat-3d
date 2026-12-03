// Connection admission (#75), transport-free: the per-address cap, the
// backoff after failed authentication, eviction of unauthenticated
// connections when full, and the loopback exemption.

#include <cstdint>
#include <limits>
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
    c.max_per_address = 2;
    c.eviction_grace = 1.0F;
    c.failure_backoff = 2.0F;
    return c;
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
    ASSERT_TRUE(a.request(1, addr(10, 0, 0, 1), 0.0).admit);
    ASSERT_TRUE(a.request(2, addr(10, 0, 0, 2), 0.2).admit);
    ASSERT_TRUE(a.request(3, addr(10, 0, 0, 3), 0.4).admit);
    a.authenticated(1); // the oldest is a real player

    const auto early = a.request(4, k_player, 0.5);
    EXPECT_FALSE(early.admit) << "nobody is past the grace period yet";
    EXPECT_EQ(early.refusal, CloseReason::server_full);

    const auto later = a.request(5, k_player, 1.5);
    ASSERT_TRUE(later.admit);
    ASSERT_TRUE(later.evict.has_value());
    EXPECT_EQ(*later.evict, 2U) << "oldest unauthenticated, not the authenticated peer";
    EXPECT_EQ(a.count(), 3U);
    EXPECT_EQ(a.unauthenticated_count(), 2U);

    a.authenticated(3);
    a.authenticated(5);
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
    EXPECT_TRUE(engine::net::validate(c).has_value());
    c.max_per_address = 0;
    EXPECT_FALSE(engine::net::validate(c).has_value());
    c = ServerConfig{};
    c.eviction_grace = -1.0F;
    EXPECT_FALSE(engine::net::validate(c).has_value());
    c = ServerConfig{};
    c.failure_backoff = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(engine::net::validate(c).has_value());
}

TEST(NetAdmission, NewCloseReasonsHaveNames) {
    for (const CloseReason r :
         {CloseReason::address_limit, CloseReason::retry_later, CloseReason::evicted}) {
        EXPECT_EQ(engine::net::close_reason_name(static_cast<std::int32_t>(r)).find("transport"),
                  std::string::npos);
    }
}

} // namespace
