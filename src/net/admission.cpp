// Connection admission (#75): per-address cap, failure backoff and eviction
// of unauthenticated connections. See include/engine/net/admission.hpp.

#include "engine/net/admission.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace engine::net {

namespace {

[[nodiscard]] bool is_loopback(std::uint32_t address) { return (address >> 24U) == 127U; }

[[nodiscard]] bool backoff_reason(CloseReason reason) {
    return reason == CloseReason::auth_failed || reason == CloseReason::auth_timeout;
}

} // namespace

std::optional<std::uint32_t> ipv4_of_peer(std::span<const std::uint8_t, 16> b) {
    for (std::size_t i = 0; i < 10; ++i) {
        if (b[i] != 0) return std::nullopt;
    }
    if (b[10] != 0xFFU || b[11] != 0xFFU) return std::nullopt;
    return (std::uint32_t{b[12]} << 24U) | (std::uint32_t{b[13]} << 16U) |
           (std::uint32_t{b[14]} << 8U) | std::uint32_t{b[15]};
}

ConnectionAdmission::ConnectionAdmission(const ServerConfig& config) : config_(config) {}

bool ConnectionAdmission::limited(std::uint32_t address) const {
    return config_.limit_loopback || !is_loopback(address);
}

std::size_t ConnectionAdmission::unauthenticated_count() const {
    return static_cast<std::size_t>(std::count_if(
        connections_.begin(), connections_.end(),
        [](const auto& entry) { return !entry.second.authenticated; }));
}

std::unordered_map<ConnectionKey, ConnectionAdmission::Connection>::const_iterator
ConnectionAdmission::oldest_evictable() const {
    auto victim = connections_.end();
    for (auto it = connections_.begin(); it != connections_.end(); ++it) {
        const Connection& c = it->second;
        // previous_poll_ - since >= grace: a whole poll ran after the grace
        // expired (admission.hpp). `now` alone would count time the host
        // spent stalled with the peer's hello unread.
        if (c.authenticated ||
            previous_poll_ - c.since < static_cast<double>(config_.eviction_grace)) {
            continue;
        }
        if (victim == connections_.end() || c.since < victim->second.since ||
            (c.since == victim->second.since && it->first < victim->first)) {
            victim = it;
        }
    }
    return victim;
}

void ConnectionAdmission::prune_backoff(double now) {
    std::erase_if(backoff_until_, [now](const auto& entry) { return entry.second <= now; });
}

ConnectionAdmission::Decision ConnectionAdmission::request(ConnectionKey key,
                                                           std::uint32_t address, double now) {
    Decision d;
    if (connections_.contains(key)) return d; // the transport never reuses a live key

    if (limited(address)) {
        prune_backoff(now);
        if (backoff_until_.contains(address)) {
            d.refusal = CloseReason::retry_later;
            return d;
        }
        const auto from_address = std::count_if(
            connections_.begin(), connections_.end(),
            [address](const auto& entry) { return entry.second.address == address; });
        if (static_cast<std::size_t>(from_address) >= config_.max_per_address) {
            d.refusal = CloseReason::address_limit;
            return d;
        }
    }

    // Over the pending cap, or no slot left: make room by evicting the oldest
    // unauthenticated connection that has had its grace period; never an
    // authenticated one. Evicting for the cap frees a slot too, so at most
    // one eviction serves both limits.
    if (unauthenticated_count() >= effective_max_pending(config_) ||
        connections_.size() >= config_.max_clients) {
        const auto victim = oldest_evictable();
        if (victim == connections_.end()) {
            d.refusal = CloseReason::server_full;
            return d;
        }
        d.evict = victim->first;
        connections_.erase(victim);
    }

    connections_.emplace(key, Connection{address, now, false});
    d.admit = true;
    return d;
}

void ConnectionAdmission::authenticated(ConnectionKey key) {
    if (const auto it = connections_.find(key); it != connections_.end()) {
        it->second.authenticated = true;
    }
}

void ConnectionAdmission::closed(ConnectionKey key, CloseReason reason, double now) {
    const auto it = connections_.find(key);
    if (it == connections_.end()) return;
    const std::uint32_t address = it->second.address;
    connections_.erase(it);
    if (backoff_reason(reason)) back_off(address, now);
}

void ConnectionAdmission::closed_by_peer(ConnectionKey key, double now) {
    const auto it = connections_.find(key);
    if (it == connections_.end()) return;
    const Connection c = it->second;
    connections_.erase(it);
    if (!c.authenticated) back_off(c.address, now);
}

void ConnectionAdmission::back_off(std::uint32_t address, double now) {
    if (!(config_.failure_backoff > 0.0F) || !limited(address)) return;
    prune_backoff(now);
    if (!backoff_until_.contains(address) && backoff_until_.size() >= max_backoff_entries) {
        // Bounded: forget the entry closest to expiring.
        const auto soonest = std::min_element(
            backoff_until_.begin(), backoff_until_.end(),
            [](const auto& a, const auto& b) { return a.second < b.second; });
        backoff_until_.erase(soonest);
    }
    backoff_until_[address] = now + static_cast<double>(config_.failure_backoff);
}

} // namespace engine::net
