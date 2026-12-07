#include "engine/asset/asset_manager.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/utf8_path.hpp"

#include <cstddef>
#include <string>
#include <system_error>

namespace engine::asset {

namespace {

// ---------------------------------------------------------------------------
// xxHash64 (canonical, seed 0). Hand-rolled to avoid pulling in a dependency
// for a single 64-bit non-cryptographic hash. Byte-wise reads keep it
// endian-safe and free of strict-aliasing concerns. Reference test vector:
// XXH64("") == 0xEF46DB3751D8E999.
// ---------------------------------------------------------------------------
constexpr std::uint64_t kPrime1 = 11400714785074694791ULL;
constexpr std::uint64_t kPrime2 = 14029467366897019727ULL;
constexpr std::uint64_t kPrime3 = 1609587929392839161ULL;
constexpr std::uint64_t kPrime4 = 9650029242287828579ULL;
constexpr std::uint64_t kPrime5 = 2870177450012600261ULL;

[[nodiscard]] std::uint64_t rotl(std::uint64_t x, int r) noexcept {
    return (x << r) | (x >> (64 - r));
}

[[nodiscard]] std::uint64_t read64_le(const std::uint8_t* p) noexcept {
    return static_cast<std::uint64_t>(p[0]) | (static_cast<std::uint64_t>(p[1]) << 8) |
           (static_cast<std::uint64_t>(p[2]) << 16) | (static_cast<std::uint64_t>(p[3]) << 24) |
           (static_cast<std::uint64_t>(p[4]) << 32) | (static_cast<std::uint64_t>(p[5]) << 40) |
           (static_cast<std::uint64_t>(p[6]) << 48) | (static_cast<std::uint64_t>(p[7]) << 56);
}

[[nodiscard]] std::uint32_t read32_le(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

[[nodiscard]] std::uint64_t xxh_round(std::uint64_t acc, std::uint64_t input) noexcept {
    acc += input * kPrime2;
    acc = rotl(acc, 31);
    acc *= kPrime1;
    return acc;
}

[[nodiscard]] std::uint64_t xxh_merge_round(std::uint64_t acc, std::uint64_t val) noexcept {
    val = xxh_round(0, val);
    acc ^= val;
    acc = acc * kPrime1 + kPrime4;
    return acc;
}

[[nodiscard]] std::uint64_t xxhash64(const void* data, std::size_t len) noexcept {
    const auto* p = static_cast<const std::uint8_t*>(data);
    const std::uint8_t* const end = p + len;
    std::uint64_t h64 = 0;

    if (len >= 32) {
        const std::uint8_t* const limit = end - 32;
        std::uint64_t v1 = kPrime1 + kPrime2;
        std::uint64_t v2 = kPrime2;
        std::uint64_t v3 = 0;
        std::uint64_t v4 = 0ULL - kPrime1;
        do {
            v1 = xxh_round(v1, read64_le(p)); p += 8;
            v2 = xxh_round(v2, read64_le(p)); p += 8;
            v3 = xxh_round(v3, read64_le(p)); p += 8;
            v4 = xxh_round(v4, read64_le(p)); p += 8;
        } while (p <= limit);

        h64 = rotl(v1, 1) + rotl(v2, 7) + rotl(v3, 12) + rotl(v4, 18);
        h64 = xxh_merge_round(h64, v1);
        h64 = xxh_merge_round(h64, v2);
        h64 = xxh_merge_round(h64, v3);
        h64 = xxh_merge_round(h64, v4);
    } else {
        h64 = kPrime5;
    }

    h64 += static_cast<std::uint64_t>(len);

    while (p + 8 <= end) {
        h64 ^= xxh_round(0, read64_le(p));
        h64 = rotl(h64, 27) * kPrime1 + kPrime4;
        p += 8;
    }
    if (p + 4 <= end) {
        h64 ^= static_cast<std::uint64_t>(read32_le(p)) * kPrime1;
        h64 = rotl(h64, 23) * kPrime2 + kPrime3;
        p += 4;
    }
    while (p < end) {
        h64 ^= static_cast<std::uint64_t>(*p) * kPrime5;
        h64 = rotl(h64, 11) * kPrime1;
        ++p;
    }

    h64 ^= h64 >> 33;
    h64 *= kPrime2;
    h64 ^= h64 >> 29;
    h64 *= kPrime3;
    h64 ^= h64 >> 32;
    return h64;
}

} // namespace

std::string canonical_asset_key(std::string_view relative_path) {
    // Normalise so "a/b.gltf", "./a/b.gltf", and "a\\b.gltf" map to one key.
    return core::path_to_generic_utf8(std::filesystem::path(relative_path).lexically_normal());
}

AssetId asset_id_from_path(std::string_view relative_path) {
    const std::string canonical = canonical_asset_key(relative_path);
    return AssetId{xxhash64(canonical.data(), canonical.size())};
}

AssetId asset_id_from_guid(const asset_db::Guid& guid, std::string_view sub) {
    std::string bytes;
    bytes.reserve(16 + sub.size());
    for (const std::uint64_t word : {guid.hi, guid.lo}) {
        for (int shift = 56; shift >= 0; shift -= 8) bytes.push_back(static_cast<char>((word >> static_cast<unsigned>(shift)) & 0xFFU));
    }
    bytes += sub;
    return AssetId{xxhash64(bytes.data(), bytes.size())};
}

void AssetManager::attach_database(std::shared_ptr<asset_db::AssetDatabase> database) {
    database_ = std::move(database);
}

ResolvedId AssetManager::resolve_id(std::string_view relative_path) const {
    const std::string key = canonical_asset_key(relative_path);
    if (database_) {
        // `path#sub`: the file is what has an identity, the sub key names a part.
        const std::size_t hash = key.find('#');
        const std::string_view file = std::string_view(key).substr(0, hash);
        const std::string_view sub = hash == std::string::npos ? std::string_view() : std::string_view(key).substr(hash);
        if (const asset_db::IndexEntry* entry = database_->snapshot()->find_path(file)) {
            return {asset_id_from_guid(entry->guid, sub), entry->guid};
        }
    }
    return {AssetId{xxhash64(key.data(), key.size())}, {}};
}

std::size_t AssetManager::source_changed(std::string_view path) {
    std::size_t n = 0;
    if (database_) {
        // The index first: after this the path's GUID is the one on disk now.
        (void)database_->rescan();
        if (const auto guid = database_->guid_of(path)) n += invalidate(*guid);
    }
    return n + invalidate(path);
}

std::size_t AssetManager::refresh_source(const asset_db::Guid& guid, const std::filesystem::path& file) {
    std::error_code ec;
    SourceStamp now;
    now.size = std::filesystem::file_size(file, ec);
    if (ec) return 0;
    now.time = std::filesystem::last_write_time(file, ec);
    if (ec) return 0;
    const auto [it, inserted] = sources_.try_emplace("guid:" + asset_db::guid_to_string(guid), now);
    if (inserted) return 0;
    const bool changed = it->second.size != now.size || it->second.time != now.time;
    it->second = now;
    return changed ? invalidate(guid) : 0;
}

std::size_t AssetManager::refresh_source(std::string_view key, const std::filesystem::path& file) {
    std::error_code ec;
    SourceStamp now;
    now.size = std::filesystem::file_size(file, ec);
    if (ec) return 0; // the load reports a missing file itself
    now.time = std::filesystem::last_write_time(file, ec);
    if (ec) return 0;
    const auto [it, inserted] = sources_.try_emplace(canonical_asset_key(key), now);
    if (inserted) return 0;
    const bool changed = it->second.size != now.size || it->second.time != now.time;
    it->second = now;
    return changed ? invalidate(key) : 0;
}

} // namespace engine::asset
