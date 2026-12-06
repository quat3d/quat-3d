#include "scan_cache.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <span>

#include "engine/asset_db/asset_database.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/xxhash64.hpp"

namespace engine::asset_db {

namespace {

constexpr std::string_view  k_header = "quat-assetdb-cache 1\n";
constexpr std::string_view  k_trailer = "xxh64 ";
constexpr std::uint64_t     k_max_cache_bytes = 256ULL << 20U;

[[nodiscard]] std::uint64_t hash_text(std::string_view text) {
    return core::xxhash64(std::as_bytes(std::span<const char>(text.data(), text.size())));
}

[[nodiscard]] std::string hex16(std::uint64_t v) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string                out(16, '0');
    for (std::size_t i = 0; i < 16; ++i) out[i] = digits[(v >> (60U - 4U * i)) & 0xFU];
    return out;
}

[[nodiscard]] bool parse_int(std::string_view text, std::int64_t& out) {
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
    return ec == std::errc{} && end == text.data() + text.size();
}

[[nodiscard]] std::optional<AssetType> parse_type(std::string_view name) {
    if (name == "folder") return AssetType{asset::AssetKind::other, true};
    const auto kind = asset::asset_kind_from_name(name);
    if (!kind || *kind == asset::AssetKind::other) return std::nullopt;
    return AssetType{*kind, false};
}

} // namespace

CacheFile load_cache(const std::filesystem::path& project_root) {
    CacheFile out;
    auto      bytes = core::read_confined(project_root, k_cache_path, k_max_cache_bytes);
    if (!bytes) return out;
    std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    if (!text.starts_with(k_header)) return out;
    const std::size_t trailer_at = text.rfind(k_trailer);
    if (trailer_at == std::string::npos || trailer_at == 0 || text[trailer_at - 1] != '\n') return out;
    const std::string_view body = std::string_view(text).substr(0, trailer_at);
    std::string_view       stored = std::string_view(text).substr(trailer_at + k_trailer.size());
    while (!stored.empty() && (stored.back() == '\n' || stored.back() == '\r')) stored.remove_suffix(1);
    if (stored != hex16(hash_text(body))) return out;

    std::string_view rest = body.substr(k_header.size());
    while (!rest.empty()) {
        const std::size_t eol = rest.find('\n');
        if (eol == std::string_view::npos) return {};
        std::string_view line = rest.substr(0, eol);
        rest.remove_prefix(eol + 1);
        std::string_view fields[5];
        for (std::size_t i = 0; i < 5; ++i) {
            const std::size_t tab = line.find('\t');
            if ((i < 4) != (tab != std::string_view::npos)) return {};
            fields[i] = line.substr(0, tab);
            if (tab != std::string_view::npos) line.remove_prefix(tab + 1);
        }
        CacheRecord rec;
        const auto  guid = guid_from_string(fields[3]);
        const auto  type = parse_type(fields[4]);
        if (fields[0].empty() || !guid || !type || !parse_int(fields[1], rec.size) || !parse_int(fields[2], rec.mtime)) {
            return {};
        }
        rec.guid = *guid;
        rec.type = *type;
        out.records.emplace(std::string(fields[0]), rec);
    }
    out.bytes = std::move(text);
    return out;
}

std::string serialize_cache(const std::unordered_map<std::string, CacheRecord>& records) {
    std::vector<const std::pair<const std::string, CacheRecord>*> sorted;
    sorted.reserve(records.size());
    for (const auto& r : records) sorted.push_back(&r);
    std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) { return a->first < b->first; });
    std::string out(k_header);
    for (const auto* r : sorted) {
        out += r->first;
        out += '\t';
        out += std::to_string(r->second.size);
        out += '\t';
        out += std::to_string(r->second.mtime);
        out += '\t';
        out += guid_to_string(r->second.guid);
        out += '\t';
        out += type_name(r->second.type);
        out += '\n';
    }
    out += k_trailer;
    out += hex16(hash_text(std::string_view(out).substr(0, out.size() - k_trailer.size())));
    out += '\n';
    return out;
}

} // namespace engine::asset_db
