// asset.list (issue #278): discover the project's assets of every kind —
// models, textures, audio clips, HDRIs, scenes, animations, scripts, ... —
// so a client stops guessing paths for audio_source.clip, material maps,
// environment HDRIs and scene.load. Kinds come from the engine's one
// extension table (engine/asset/asset_kind.hpp, shared with the editor's
// asset browser); content checks split .json into scenes and other data and
// find the glTF files that carry animations. Paths stay inside the project.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/asset/asset_kind.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

namespace fs = std::filesystem;
using asset::AssetKind;

constexpr int           k_default_limit = 1000;
constexpr int           k_max_limit = 10'000;
constexpr std::size_t   k_max_visited = 200'000;       // directory entries walked per call
constexpr std::uintmax_t k_max_sniff_bytes = 64ULL << 20; // JSON read for a content check

// ---- glob ------------------------------------------------------------------------

// `*` and `?` match within one path segment, `**` across segments. Rolling
// dynamic programming: O(pattern x text), no backtracking blow-up.
[[nodiscard]] bool glob_match(std::string_view pattern, std::string_view text) {
    std::vector<char> prev(text.size() + 1, 0);
    std::vector<char> cur(text.size() + 1, 0);
    prev[0] = 1;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const char p = pattern[i];
        const bool deep = p == '*' && i + 1 < pattern.size() && pattern[i + 1] == '*';
        cur[0] = (p == '*') ? prev[0] : 0;
        for (std::size_t j = 1; j <= text.size(); ++j) {
            const char c = text[j - 1];
            if (p == '*') {
                // Zero characters, or one more (not a '/' unless `**`).
                cur[j] = static_cast<char>(prev[j] || (cur[j - 1] && (deep || c != '/')));
            } else if (p == '?') {
                cur[j] = static_cast<char>(prev[j - 1] && c != '/');
            } else {
                cur[j] = static_cast<char>(prev[j - 1] && c == p);
            }
        }
        if (deep) ++i; // the second '*' of `**` is consumed with the first
        std::swap(prev, cur);
    }
    return prev[text.size()] != 0;
}

// ---- content checks --------------------------------------------------------------

[[nodiscard]] std::optional<std::string> read_text(const fs::path& path, std::uintmax_t size) {
    if (size > k_max_sniff_bytes) return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The JSON chunk of a .glb (binary glTF 2.0 container), or nullopt.
[[nodiscard]] std::optional<std::string> glb_json(const fs::path& path, std::uintmax_t size) {
    std::ifstream in(path, std::ios::binary);
    std::array<char, 20> head{};
    if (!in || size < head.size() || !in.read(head.data(), head.size())) return std::nullopt;
    const auto u32 = [&head](std::size_t at) {
        std::uint32_t v = 0;
        std::memcpy(&v, head.data() + at, sizeof(v)); // little-endian on every target
        return v;
    };
    constexpr std::uint32_t k_magic = 0x46546C67U; // "glTF"
    constexpr std::uint32_t k_json = 0x4E4F534AU;  // "JSON"
    const std::uint32_t chunk = u32(12);
    if (u32(0) != k_magic || u32(16) != k_json || chunk > k_max_sniff_bytes || chunk > size - head.size()) {
        return std::nullopt;
    }
    std::string json(chunk, '\0');
    if (!in.read(json.data(), static_cast<std::streamsize>(chunk))) return std::nullopt;
    return json;
}

struct GltfContents {
    std::size_t meshes = 0;
    std::size_t animations = 0;
};

[[nodiscard]] std::optional<GltfContents> gltf_contents(const fs::path& path, std::uintmax_t size) {
    std::string ext = core::path_to_utf8(path.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool binary = ext == ".glb";
    const std::optional<std::string> text = binary ? glb_json(path, size) : read_text(path, size);
    if (!text) return std::nullopt;
    const Json doc = Json::parse(*text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded() || !doc.is_object()) return std::nullopt;
    const auto count = [&doc](const char* key) -> std::size_t {
        const auto it = doc.find(key);
        return it != doc.end() && it->is_array() ? it->size() : 0;
    };
    return GltfContents{count("meshes"), count("animations")};
}

// A scene file holds {"entities": [...]} (scene.save writes it).
[[nodiscard]] bool is_scene_file(const fs::path& path, std::uintmax_t size) {
    const std::optional<std::string> text = read_text(path, size);
    if (!text) return false;
    const Json doc = Json::parse(*text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded() || !doc.is_object()) return false;
    const auto it = doc.find("entities");
    return it != doc.end() && it->is_array();
}

// ---- listing ----------------------------------------------------------------------

struct Query {
    std::optional<AssetKind> kind; // nullopt: any
    std::string              glob;
    std::size_t              limit = k_default_limit;
};

struct Listing {
    std::vector<Json> assets;
    bool              truncated = false;
    std::size_t       visited = 0;
};

[[nodiscard]] bool wants_content_check(const Query& q, AssetKind by_extension) {
    if (by_extension == AssetKind::data) {
        return !q.kind || *q.kind == AssetKind::scene || *q.kind == AssetKind::data;
    }
    if (by_extension == AssetKind::model) {
        return !q.kind || *q.kind == AssetKind::model || *q.kind == AssetKind::animation;
    }
    return false;
}

// Adds `file` (project-relative `rel`) to `out` when it matches the query.
void consider(const Query& q, const fs::path& file, const std::string& rel, std::uintmax_t bytes,
              Listing& out) {
    AssetKind kind = asset::asset_kind_from_extension(file);
    // Cheap filters first: the extension already rules most files out.
    const bool model_file = kind == AssetKind::model;
    if (q.kind && !(*q.kind == kind || (model_file && *q.kind == AssetKind::animation) ||
                    (kind == AssetKind::data && *q.kind == AssetKind::scene))) {
        return;
    }
    if (!q.glob.empty()) {
        const bool by_name = q.glob.find('/') == std::string::npos;
        const std::string name = core::path_to_utf8(file.filename());
        if (!glob_match(q.glob, by_name ? std::string_view(name) : std::string_view(rel))) return;
    }
    std::optional<std::size_t> animations;
    if (wants_content_check(q, kind)) {
        if (model_file) {
            if (const auto c = gltf_contents(file, bytes)) {
                animations = c->animations;
                if (c->animations > 0 && c->meshes == 0) kind = AssetKind::animation;
            }
        } else if (is_scene_file(file, bytes)) {
            kind = AssetKind::scene;
        }
    }
    if (q.kind) {
        // "model" lists every glTF; "animation" those that carry animations.
        const bool match = *q.kind == AssetKind::animation ? model_file && animations.value_or(0) > 0
                           : *q.kind == AssetKind::model ? model_file
                                                         : *q.kind == kind;
        if (!match) return;
    }
    if (out.assets.size() >= q.limit) {
        out.truncated = true;
        return;
    }
    Json entry{{"path", rel}, {"kind", std::string(asset::asset_kind_name(kind))}, {"bytes", bytes}};
    if (animations) entry["animations"] = *animations;
    out.assets.push_back(std::move(entry));
}

// Walks `dir` (inside `canon_root`): hidden entries are skipped, directory
// symlinks are not followed, and file symlinks resolving outside the project
// are left out. The engine builds without exceptions: increment(ec) only.
void walk(const Query& q, const fs::path& root, const fs::path& canon_root, const fs::path& dir,
          Listing& out) {
    std::error_code ec;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
        if (++out.visited > k_max_visited) {
            out.truncated = true;
            return;
        }
        const std::string name = core::path_to_utf8(it->path().filename());
        std::error_code type_ec;
        if (name.empty() || name.front() == '.') {
            if (it->is_directory(type_ec)) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(type_ec) || type_ec) continue;
        if (it->is_symlink(type_ec)) {
            std::error_code link_ec;
            const fs::path target = fs::canonical(it->path(), link_ec);
            if (link_ec || core::relative_inside(canon_root, target).empty()) continue;
        }
        std::error_code size_ec;
        const std::uintmax_t bytes = it->file_size(size_ec);
        const std::string rel = core::path_to_generic_utf8(it->path().lexically_relative(root));
        consider(q, it->path(), rel, size_ec ? 0 : bytes, out);
    }
}

[[nodiscard]] std::string kind_names() {
    std::string out;
    for (const AssetKind k : asset::asset_kinds()) out += std::string(asset::asset_kind_name(k)) + ", ";
    return out + "any";
}

// {kind?=any, under?, glob?, limit?=1000} -> {assets: [{path, kind, bytes, animations?}], truncated?}.
RpcResult asset_list(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    std::string kind_name;
    std::string under;
    Query q;
    int limit = k_default_limit;
    f.string("kind", kind_name, 32).string("under", under, 4096).string("glob", q.glob, 256);
    f.integer("limit", limit, 1, k_max_limit);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    q.limit = static_cast<std::size_t>(limit);
    if (!kind_name.empty() && kind_name != "any") {
        q.kind = asset::asset_kind_from_name(kind_name);
        if (!q.kind) return bad_params("kind: unknown kind '" + kind_name + "' (" + kind_names() + ")");
    }
    if (!ctx.services.project_root) return unavailable("project file access");
    const fs::path root = ctx.services.project_root();
    std::error_code ec;
    fs::path canon_root = fs::weakly_canonical(root, ec);
    if (ec) return rpc_fail(rpc_code::failed, "the project root cannot be resolved");
    if (!canon_root.has_filename()) canon_root = canon_root.parent_path();

    std::vector<fs::path> dirs;
    if (under == "." || under == "./") {
        dirs.push_back(root); // the whole project (confine_to_root refuses the root itself)
    } else if (!under.empty()) {
        auto dir = core::confine_to_root(root, under);
        if (!dir) return bad_params("under: " + dir.error().message);
        if (!fs::is_directory(*dir, ec)) {
            return rpc_fail(rpc_code::not_found, "under: no folder '" + under + "' in the project");
        }
        dirs.push_back(*dir);
    } else {
        for (const std::string_view sub : asset::k_asset_roots) {
            const fs::path dir = root / fs::path(sub);
            if (fs::is_directory(dir, ec) && !core::relative_inside(canon_root, fs::weakly_canonical(dir, ec)).empty()) {
                dirs.push_back(dir);
            }
        }
    }

    Listing listing;
    for (const fs::path& dir : dirs) walk(q, root, canon_root, dir, listing);
    std::sort(listing.assets.begin(), listing.assets.end(),
              [](const Json& a, const Json& b) { return a["path"] < b["path"]; });
    Json searched = Json::array();
    for (const fs::path& d : dirs) searched.push_back(core::path_to_generic_utf8(d.lexically_relative(root)));
    Json out{{"assets", std::move(listing.assets)}, {"searched", std::move(searched)}};
    if (listing.truncated) out["truncated"] = true;
    return out;
}

} // namespace

void register_asset_list_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("asset.list",
                      "Project assets by kind: {kind?: model|animation|texture|hdri|audio|scene|data|"
                      "shader|script|lut|font|text|other|any, under?, glob?, limit?=1000} -> "
                      "{assets: [{path, kind, bytes, animations?}], searched, truncated?}.",
                      [ctx](const Json& p) { return asset_list(*ctx, p); });
}

} // namespace engine::remote::world
