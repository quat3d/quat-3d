// Transport helpers that need no GameNetworkingSockets: address parsing,
// server-config validation and close-reason names (declared in transport.hpp).

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "engine/net/transport.hpp"

namespace engine::net {

// Parsed here rather than with SteamNetworkingIPAddr::ParseString, which the
// Windows GNS DLL does not export (SetIPv4 is header-inline). Strict: exactly
// four decimal parts of 1-3 digits, no signs, spaces or trailing text.
std::optional<std::uint32_t> parse_ipv4(std::string_view text) {
    if (text == "localhost") text = loopback_address;
    std::uint32_t address = 0;
    std::size_t   at = 0;
    for (int part = 0; part < 4; ++part) {
        if (part > 0) {
            if (at >= text.size() || text[at] != '.') return std::nullopt;
            ++at;
        }
        const std::size_t begin = at;
        while (at < text.size() && at - begin < 4 && text[at] >= '0' && text[at] <= '9') ++at;
        if (at == begin || at - begin > 3) return std::nullopt;
        unsigned octet = 0;
        const auto [end, ec] = std::from_chars(text.data() + begin, text.data() + at, octet);
        if (ec != std::errc{} || end != text.data() + at || octet > 255U) return std::nullopt;
        address = (address << 8U) | octet;
    }
    if (at != text.size()) return std::nullopt;
    return address;
}

std::string close_reason_name(std::int32_t end_reason) {
    switch (static_cast<CloseReason>(end_reason)) {
    case CloseReason::none:
        return "unknown";
    case CloseReason::server_full:
        return "server full";
    case CloseReason::auth_failed:
        return "authentication failed";
    case CloseReason::auth_timeout:
        return "authentication timed out";
    case CloseReason::rate_limited:
        return "rate limited";
    case CloseReason::kicked:
        return "kicked";
    case CloseReason::shutdown:
        return "shut down";
    case CloseReason::address_limit:
        return "too many connections from this address";
    case CloseReason::retry_later:
        return "a connection from this address failed or quit before authenticating; retry "
               "later";
    case CloseReason::evicted:
        return "not authenticated in time to keep a slot on a full server";
    case CloseReason::unsupported_address:
        return "only IPv4 peers are accepted";
    }
    return "transport end code " + std::to_string(end_reason);
}

std::uint32_t effective_max_pending(const ServerConfig& config) {
    return config.max_pending != 0 ? config.max_pending : std::max(1U, config.max_clients / 2U);
}

std::expected<void, core::Error> validate(const ServerConfig& config) {
    if (!parse_ipv4(config.bind)) {
        return std::unexpected(core::make_error(
            "net: bad bind address '" + config.bind +
            "' (expected an IPv4 address such as 127.0.0.1 or 0.0.0.0)"));
    }
    if (config.port == 0) {
        // GNS would report it as "port in use"; say what is wrong.
        return std::unexpected(core::make_error(
            "net: port 0 is not supported (GameNetworkingSockets needs a port of 1-65535)"));
    }
    if (config.max_clients == 0) {
        return std::unexpected(core::make_error("net: max_clients must be at least 1"));
    }
    if (config.max_per_address == 0) {
        return std::unexpected(core::make_error("net: max_per_address must be at least 1"));
    }
    if (!std::isfinite(config.eviction_grace) || config.eviction_grace < 0.0F) {
        return std::unexpected(
            core::make_error("net: eviction_grace must be a finite number of seconds >= 0"));
    }
    if (!std::isfinite(config.failure_backoff) || config.failure_backoff < 0.0F) {
        return std::unexpected(
            core::make_error("net: failure_backoff must be a finite number of seconds >= 0"));
    }
    return {};
}

std::optional<std::string> loopback_exemption_warning(const ServerConfig& config) {
    const std::optional<std::uint32_t> bind = parse_ipv4(config.bind);
    if (!bind || (*bind >> 24U) == 127U || config.limit_loopback) return std::nullopt;
    return "[net] note: peers arriving from 127.0.0.0/8 skip the per-address connection cap "
           "and retry backoff; if a local relay or tunnel forwards remote players, set "
           "QUAT_NET_LIMIT_LOOPBACK=1";
}

} // namespace engine::net
