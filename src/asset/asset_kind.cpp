#include "engine/asset/asset_kind.hpp"

#include <algorithm>
#include <cctype>
#include <string>

#include "engine/core/utf8_path.hpp"

namespace engine::asset {

namespace {

struct ExtensionKind {
    std::string_view extension; // lower case, with the dot
    AssetKind        kind;
};

// The table (issue #278: one table for the asset browser and asset.list).
constexpr std::array k_extensions = {
    ExtensionKind{".gltf", AssetKind::model},   ExtensionKind{".glb", AssetKind::model},
    ExtensionKind{".png", AssetKind::texture},  ExtensionKind{".jpg", AssetKind::texture},
    ExtensionKind{".jpeg", AssetKind::texture}, ExtensionKind{".ktx2", AssetKind::texture},
    ExtensionKind{".exr", AssetKind::texture},  ExtensionKind{".hdr", AssetKind::hdri},
    ExtensionKind{".wav", AssetKind::audio},    ExtensionKind{".flac", AssetKind::audio},
    ExtensionKind{".mp3", AssetKind::audio},    ExtensionKind{".ogg", AssetKind::audio},
    ExtensionKind{".json", AssetKind::data},    ExtensionKind{".slang", AssetKind::shader},
    ExtensionKind{".lua", AssetKind::script},   ExtensionKind{".cube", AssetKind::lut},
    ExtensionKind{".ttf", AssetKind::font},     ExtensionKind{".otf", AssetKind::font},
    ExtensionKind{".txt", AssetKind::text},     ExtensionKind{".md", AssetKind::text},
    ExtensionKind{".rtsmap", AssetKind::map},
};

struct KindName {
    AssetKind        kind;
    std::string_view name;
};

constexpr std::array k_names = {
    KindName{AssetKind::other, "other"},     KindName{AssetKind::model, "model"},
    KindName{AssetKind::animation, "animation"}, KindName{AssetKind::texture, "texture"},
    KindName{AssetKind::hdri, "hdri"},       KindName{AssetKind::audio, "audio"},
    KindName{AssetKind::scene, "scene"},     KindName{AssetKind::data, "data"},
    KindName{AssetKind::shader, "shader"},   KindName{AssetKind::script, "script"},
    KindName{AssetKind::lut, "lut"},         KindName{AssetKind::font, "font"},
    KindName{AssetKind::text, "text"},     KindName{AssetKind::map, "map"},
    KindName{AssetKind::prefab, "prefab"},
};

} // namespace

AssetKind asset_kind_from_extension(const std::filesystem::path& path) {
    // `<name>.prefab.json`: the double extension names a prefab (E3), whatever its JSON holds.
    std::string file = core::path_to_utf8(path.filename());
    std::transform(file.begin(), file.end(), file.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    constexpr std::string_view k_prefab_suffix = ".prefab.json";
    if (file.size() > k_prefab_suffix.size() && file.ends_with(k_prefab_suffix)) return AssetKind::prefab;
    std::string ext = core::path_to_utf8(path.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const ExtensionKind& e : k_extensions) {
        if (e.extension == ext) return e.kind;
    }
    return AssetKind::other;
}

std::string_view asset_kind_name(AssetKind kind) {
    for (const KindName& n : k_names) {
        if (n.kind == kind) return n.name;
    }
    return "other";
}

std::optional<AssetKind> asset_kind_from_name(std::string_view name) {
    for (const KindName& n : k_names) {
        if (n.name == name) return n.kind;
    }
    return std::nullopt;
}

std::array<AssetKind, 15> asset_kinds() {
    std::array<AssetKind, 14> out{};
    static_assert(k_names.size() == out.size());
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = k_names[i].kind;
    return out;
}

} // namespace engine::asset
