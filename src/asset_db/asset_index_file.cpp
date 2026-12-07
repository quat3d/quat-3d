#include "engine/asset_db/asset_index_file.hpp"

#include <algorithm>
#include <charconv>
#include <unordered_set>

#include <nlohmann/json.hpp>

#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/xxhash64.hpp"

namespace engine::asset_db {

namespace {

using nlohmann::json;
constexpr std::string_view k_trailer = "\n#xxh64 ";

[[nodiscard]] std::uint64_t hash_text(std::string_view text) {
    return core::xxhash64(std::as_bytes(std::span<const char>(text.data(), text.size())));
}

[[nodiscard]] std::string hex16(std::uint64_t v) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string                out(16, '0');
    for (std::size_t i = 0; i < 16; ++i) out[i] = digits[(v >> (60U - 4U * i)) & 0xFU];
    return out;
}

[[nodiscard]] bool parse_hex16(std::string_view text, std::uint64_t& out) {
    if (text.size() != 16) return false;
    std::uint64_t v = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v, 16);
    if (ec != std::errc{} || end != text.data() + text.size()) return false;
    for (const char c : text) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false; // lowercase only
    }
    out = v;
    return true;
}

[[nodiscard]] std::unexpected<core::Error> bad(std::string message) {
    return std::unexpected(core::Error{"assets.index: " + std::move(message)});
}

} // namespace

std::uint64_t import_settings_hash(const json& import) {
    if (import.is_null() || (import.is_object() && import.empty())) return 0;
    return hash_text(import.dump(-1, ' ', false, json::error_handler_t::replace));
}

std::string serialize_asset_index(std::vector<PackagedAsset> records) {
    std::sort(records.begin(), records.end(), [](const PackagedAsset& a, const PackagedAsset& b) { return a.path < b.path; });
    json list = json::array();
    for (const PackagedAsset& r : records) {
        list.push_back(json{{"guid", guid_to_string(r.guid)},
                            {"path", r.path},
                            {"kind", type_name(r.type)},
                            {"import", hex16(r.import_hash)}});
    }
    const json  body = {{"format", k_asset_index_format}, {"assets", std::move(list)}};
    std::string text = body.dump(-1, ' ', false, json::error_handler_t::replace);
    const std::uint64_t hash = hash_text(text);
    text += std::string(k_trailer) + hex16(hash) + "\n";
    return text;
}

std::expected<std::vector<PackagedAsset>, core::Error> parse_asset_index(std::span<const std::byte> bytes) {
    if (bytes.size() > k_asset_index_max_bytes) return bad("larger than " + std::to_string(k_asset_index_max_bytes) + " bytes");
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    const std::size_t      trailer_at = text.rfind(k_trailer);
    if (trailer_at == std::string_view::npos) return bad("no trailing hash (truncated?)");
    const std::string_view body = text.substr(0, trailer_at);
    std::string_view       stored = text.substr(trailer_at + k_trailer.size());
    while (!stored.empty() && (stored.back() == '\n' || stored.back() == '\r')) stored.remove_suffix(1);
    std::uint64_t want = 0;
    if (!parse_hex16(stored, want)) return bad("the trailing hash is malformed");
    if (want != hash_text(body)) return bad("the hash does not match the content (corrupt or edited)");
    if (json_nesting_depth(body) > k_asset_index_max_depth) return bad("nested deeper than " + std::to_string(k_asset_index_max_depth) + " levels");

    const json doc = json::parse(body.begin(), body.end(), nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded()) return bad("not valid JSON");
    core::JsonFields top(doc, "assets.index");
    std::int64_t     format = 0;
    top.integer("format", format, 0, 1'000'000);
    const json* list = top.raw("assets");
    if (auto ok = top.finish(); !ok) return std::unexpected(ok.error());
    if (!doc.contains("format")) return bad("missing \"format\"");
    if (format > k_asset_index_format) return bad("format " + std::to_string(format) + " is newer than this engine understands");
    if (format != k_asset_index_format) return bad("unsupported format " + std::to_string(format));
    if (list == nullptr || !list->is_array()) return bad("expected an \"assets\" array");
    if (list->size() > k_asset_index_max_records) return bad("more than " + std::to_string(k_asset_index_max_records) + " records");

    std::vector<PackagedAsset>          out;
    std::unordered_set<Guid, GuidHash>  guids;
    std::unordered_set<std::string>     keys;
    out.reserve(list->size());
    guids.reserve(list->size());
    keys.reserve(list->size());
    for (std::size_t i = 0; i < list->size(); ++i) {
        const std::string where = "assets[" + std::to_string(i) + "]";
        core::JsonFields  f((*list)[i], where);
        std::string       guid_text;
        std::string       kind_text;
        std::string       import_text;
        PackagedAsset     rec;
        f.string("guid", guid_text, 64).string("path", rec.path, 4096).string("kind", kind_text, 32).string("import", import_text, 32);
        if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
        const auto guid = guid_from_string(guid_text);
        if (!guid) return bad(where + ".guid: expected 32 lowercase hex digits");
        rec.guid = *guid;
        const auto normal = normalize_asset_path(rec.path);
        if (!normal || *normal != rec.path || is_hidden_path(rec.path) || is_meta_path(rec.path)) {
            return bad(where + ".path: expected a normalised project-relative path of an asset (not hidden, not a .meta)");
        }
        if (kind_text == "folder") {
            rec.type = AssetType{asset::AssetKind::other, true};
        } else {
            const auto kind = asset::asset_kind_from_name(kind_text);
            if (!kind || *kind == asset::AssetKind::other) return bad(where + ".kind: unknown kind '" + kind_text + "'");
            rec.type = AssetType{*kind, false};
        }
        if (!parse_hex16(import_text, rec.import_hash)) return bad(where + ".import: expected 16 lowercase hex digits");
        if (!out.empty() && !(out.back().path < rec.path)) return bad(where + ".path: records must be sorted by path with no repeats");
        if (!guids.insert(rec.guid).second) return bad(where + ".guid: used by another record");
        if (!keys.insert(path_key(rec.path)).second) return bad(where + ".path: differs from another record only in case");
        out.push_back(std::move(rec));
    }
    return out;
}

} // namespace engine::asset_db
