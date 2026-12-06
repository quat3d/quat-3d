#include "engine/asset_db/guid.hpp"

#include <array>
#include <random>

namespace engine::asset_db {

namespace {

constexpr std::string_view k_hex = "0123456789abcdef";

// 0-15, or -1.
[[nodiscard]] int hex_value(char c, bool lenient) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (lenient && c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

std::string guid_to_string(const Guid& guid) {
    std::string out(k_guid_chars, '0');
    for (std::size_t i = 0; i < 16; ++i) {
        out[i] = k_hex[(guid.hi >> (60U - 4U * i)) & 0xFU];
        out[16 + i] = k_hex[(guid.lo >> (60U - 4U * i)) & 0xFU];
    }
    return out;
}

std::optional<Guid> guid_from_string(std::string_view text, bool lenient) {
    if (text.size() != k_guid_chars) return std::nullopt;
    Guid out;
    for (std::size_t i = 0; i < 16; ++i) {
        const int a = hex_value(text[i], lenient);
        const int b = hex_value(text[16 + i], lenient);
        if (a < 0 || b < 0) return std::nullopt;
        out.hi = (out.hi << 4U) | static_cast<std::uint64_t>(a);
        out.lo = (out.lo << 4U) | static_cast<std::uint64_t>(b);
    }
    if (out.is_null()) return std::nullopt;
    return out;
}

Guid random_guid() {
    // One device per call: GUIDs are minted rarely and the cost is a syscall.
    std::random_device device;
    for (;;) {
        const auto word = [&device] {
            return (static_cast<std::uint64_t>(device()) << 32U) | static_cast<std::uint64_t>(device());
        };
        const Guid guid{word(), word()};
        if (!guid.is_null()) return guid;
    }
}

} // namespace engine::asset_db
