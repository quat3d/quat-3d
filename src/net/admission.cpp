// Connection admission (#75): per-address cap, failure backoff and eviction
// of unauthenticated connections. See include/engine/net/admission.hpp.

#include "engine/net/admission.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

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
        if (!evictable(it->second)) continue;
        // Oldest origin first, then oldest admission, then lowest key.
        const auto order = [](const auto& entry) {
            return std::tuple(entry.second.origin, entry.second.since, entry.first);
        };
        if (victim == connections_.end() || order(*it) < order(*victim)) victim = it;
    }
    return victim;
}

void ConnectionAdmission::prune_backoff(double now) {
    std::erase_if(backoff_, [now](const auto& entry) { return entry.second.remember_until <= now; });
}

bool ConnectionAdmission::evictable(const Connection& c) const {
    if (c.authenticated) return false;
    const double grace = static_cast<double>(config_.eviction_grace);
    // previous_poll_ - since >= grace: a whole poll ran after the grace
    // expired (admission.hpp). `now` alone would count time the host spent
    // stalled with the peer's hello unread.
    if (previous_poll_ - c.since >= grace) return true;
    // A remembered address: its origin's grace counts, once one whole poll
    // has run since this connection was admitted.
    return c.origin < c.since && previous_poll_ >= c.since && previous_poll_ - c.origin >= grace;
}

ConnectionAdmission::Decision ConnectionAdmission::request(ConnectionKey key,
                                                           std::uint32_t address, double now) {
    Decision d;
    if (connections_.contains(key)) return d; // the transport never reuses a live key

    if (limited(address)) {
        prune_backoff(now);
        if (const auto it = backoff_.find(address); it != backoff_.end() && now < it->second.until) {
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

    double origin = now;
    if (limited(address)) {
        if (const auto it = backoff_.find(address); it != backoff_.end()) {
            origin = std::min(origin, it->second.origin);
        }
    }
    connections_.emplace(key, Connection{address, now, origin, false});
    d.admit = true;
    return d;
}

void ConnectionAdmission::authenticated(ConnectionKey key) {
    if (const auto it = connections_.find(key); it != connections_.end()) {
        it->second.authenticated = true;
        backoff_.erase(it->second.address); // a proven peer's address has no history to inherit
    }
}

void ConnectionAdmission::closed(ConnectionKey key, CloseReason reason, double now) {
    const auto it = connections_.find(key);
    if (it == connections_.end()) return;
    const Connection c = it->second;
    connections_.erase(it);
    if (backoff_reason(reason) && !c.authenticated) back_off(c.address, c.origin, now);
}

void ConnectionAdmission::closed_by_peer(ConnectionKey key, double now) {
    const auto it = connections_.find(key);
    if (it == connections_.end()) return;
    const Connection c = it->second;
    connections_.erase(it);
    if (!c.authenticated) back_off(c.address, c.origin, now);
}

void ConnectionAdmission::back_off(std::uint32_t address, double origin, double now) {
    if (!(config_.failure_backoff > 0.0F) || !limited(address)) return;
    prune_backoff(now);
    const double backoff = static_cast<double>(config_.failure_backoff);
    if (const auto it = backoff_.find(address); it != backoff_.end()) {
        origin = std::min(origin, it->second.origin);
    } else if (backoff_.size() >= max_backoff_entries) {
        // Bounded: forget the entry closest to expiring.
        const auto soonest = std::min_element(backoff_.begin(), backoff_.end(), [](const auto& a, const auto& b) {
            return a.second.remember_until < b.second.remember_until;
        });
        backoff_.erase(soonest);
    }
    backoff_[address] = Backoff{now + backoff, origin, now + backoff * address_memory_factor};
}

} // namespace engine::net
