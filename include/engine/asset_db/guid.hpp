#pragma once

// Asset GUIDs (ROADMAP E2, docs/design/asset-db.md D3): 128 random bits written
// as 32 lowercase hex digits. Random, never a content hash: content changes on
// every edit, and two identical copies of a file must be two assets.

#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace engine::asset_db {

struct Guid {
    std::uint64_t hi = 0;
    std::uint64_t lo = 0;

    // The all-zero GUID is "no GUID": never minted, never accepted from a file.
    [[nodiscard]] bool is_null() const { return hi == 0 && lo == 0; }
    [[nodiscard]] auto operator<=>(const Guid&) const = default;
};

struct GuidHash {
    [[nodiscard]] std::size_t operator()(const Guid& g) const {
        // 128 random bits: folding them is enough.
        return static_cast<std::size_t>(g.hi ^ (g.lo * 0x9E3779B97F4A7C15ULL));
    }
};

inline constexpr std::size_t k_guid_chars = 32;

// 32 lowercase hex digits.
[[nodiscard]] std::string guid_to_string(const Guid& guid);

// Exactly 32 hex digits, not the null GUID. `lenient` also accepts uppercase
// (request parameters); files on disk are always lowercase (`.meta` parsing is
// strict so one asset has one spelling).
[[nodiscard]] std::optional<Guid> guid_from_string(std::string_view text, bool lenient = false);

// A fresh random GUID from the operating system's entropy source.
[[nodiscard]] Guid random_guid();

// Where new GUIDs come from. Tests pass a counter so golden hashes are stable.
using GuidSource = std::function<Guid()>;

} // namespace engine::asset_db
