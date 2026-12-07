#include "engine/asset_db/asset_meta.hpp"

#include <algorithm>

#include "engine/asset_db/import_settings.hpp"
#include "engine/core/json_fields.hpp"

namespace engine::asset_db {

namespace {

constexpr std::string_view k_folder = "folder";

// "kind 'texture' ..." messages need the name of what the file is.
[[nodiscard]] std::optional<AssetType> type_from_name(std::string_view name) {
    if (name == k_folder) return AssetType{asset::AssetKind::other, true};
    // `other` is not a kind a meta may claim: such files are not assets.
    if (const auto kind = asset::asset_kind_from_name(name); kind && *kind != asset::AssetKind::other) {
        return AssetType{*kind, false};
    }
    return std::nullopt;
}

} // namespace

// The deepest [ / { nesting in `text`, outside strings, counted without
// recursion: a hostile meta must not reach the recursive dump() in
// serialize_meta or in a reply. Unbalanced text is the parser's to refuse.
std::size_t json_nesting_depth(std::string_view text) {
    std::size_t depth = 0;
    std::size_t deepest = 0;
    bool        in_string = false;
    bool        escaped = false;
    for (const char c : text) {
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
        } else if (c == '"') {
            in_string = true;
        } else if (c == '[' || c == '{') {
            deepest = std::max(deepest, ++depth);
        } else if ((c == ']' || c == '}') && depth > 0) {
            --depth;
        }
    }
    return deepest;
}

std::string type_name(AssetType type) {
    return type.folder ? std::string(k_folder) : std::string(asset::asset_kind_name(type.kind));
}

bool type_matches(AssetType expected, AssetType written) {
    if (expected.folder != written.folder) return false;
    if (expected.folder || expected.kind == written.kind) return true;
    using asset::AssetKind;
    if (expected.kind == AssetKind::data) return written.kind == AssetKind::scene;
    if (expected.kind == AssetKind::model) return written.kind == AssetKind::animation;
    return false;
}

std::expected<AssetMeta, core::Error> parse_meta(std::span<const std::byte> bytes, AssetType expected) {
    using nlohmann::json;
    if (bytes.size() > k_meta_max_bytes) {
        return std::unexpected(core::Error{"the meta is larger than " + std::to_string(k_meta_max_bytes) + " bytes"});
    }
    const auto* text = reinterpret_cast<const char*>(bytes.data());
    if (json_nesting_depth(std::string_view(text, bytes.size())) > k_meta_max_depth) {
        return std::unexpected(core::Error{"nested deeper than " + std::to_string(k_meta_max_depth) + " levels"});
    }
    // allow_exceptions=false: the engine builds without exceptions. A truncated
    // file is a parse error, not a discarded value.
    const json doc = json::parse(text, text + bytes.size(), nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded()) return std::unexpected(core::Error{"not valid JSON (truncated?)"});

    core::JsonFields f(doc, "meta");
    std::int64_t     format = 0;
    std::string      guid_text;
    std::string      kind_text;
    f.integer("format", format, 0, 1'000'000).string("guid", guid_text, 64).string("kind", kind_text, 32);
    const json* import = f.raw("import");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());

    if (!doc.contains("format")) return std::unexpected(core::Error{"meta: missing \"format\""});
    if (format > k_meta_format) {
        return std::unexpected(core::Error{"meta: format " + std::to_string(format) +
                                           " is newer than this engine understands (" +
                                           std::to_string(k_meta_format) + ")"});
    }
    if (format != k_meta_format) {
        return std::unexpected(core::Error{"meta: unsupported format " + std::to_string(format)});
    }
    if (!doc.contains("guid")) return std::unexpected(core::Error{"meta: missing \"guid\""});
    if (!doc.contains("kind")) return std::unexpected(core::Error{"meta: missing \"kind\""});

    AssetMeta out;
    const auto guid = guid_from_string(guid_text);
    if (!guid) {
        return std::unexpected(core::Error{"meta.guid: expected 32 lowercase hex digits (not all zero)"});
    }
    out.guid = *guid;
    const auto type = type_from_name(kind_text);
    if (!type) return std::unexpected(core::Error{"meta.kind: unknown kind '" + kind_text + "'"});
    if (!type_matches(expected, *type)) {
        return std::unexpected(core::Error{"meta.kind: '" + kind_text + "' does not match the file (it is " +
                                           type_name(expected) + "); the file was replaced by another type"});
    }
    out.type = *type;
    if (import != nullptr) {
        if (!import->is_object()) return std::unexpected(core::Error{"meta.import: expected an object"});
        // The kind's schema: unknown keys and out-of-range values are errors
        // (messages start "meta.import.").
        if (auto ok = validate_import(out.type, *import); !ok) return std::unexpected(ok.error());
        out.import = *import;
    }
    return out;
}

std::string serialize_meta(const AssetMeta& meta) {
    std::string out = "{\n  \"format\": " + std::to_string(k_meta_format) + ",\n  \"guid\": \"" +
                      guid_to_string(meta.guid) + "\",\n  \"kind\": \"" + type_name(meta.type) +
                      "\",\n  \"import\": ";
    if (meta.import.empty()) {
        out += "{}";
    } else {
        // dump(2) indents from column 0: shift the continuation lines one level.
        const std::string body = meta.import.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
        for (const char c : body) {
            out += c;
            if (c == '\n') out += "  ";
        }
    }
    out += "\n}\n";
    return out;
}

} // namespace engine::asset_db
