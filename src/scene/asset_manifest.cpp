#include "engine/scene/asset_manifest.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "engine/core/confined_file.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::scene {

namespace {

using nlohmann::json;

constexpr std::uint64_t k_max_manifest_bytes = 4ULL << 20;
constexpr std::size_t   k_max_assets = 4096;
constexpr std::size_t   k_max_string = 4096;
constexpr std::size_t   k_max_scan_depth = 6;
constexpr std::size_t   k_max_scan_entries = 50000; // a huge assets tree stops the scan

[[nodiscard]] std::string folder_for(const std::string& type, const std::string& id) {
    if (type == "model") return "assets/meshes/polyhaven/" + id + "/";
    if (type == "texture") return "assets/textures/polyhaven/" + id + "/";
    if (type == "hdri") return "assets/hdri/polyhaven/" + id + "/";
    return {};
}

// An id that cannot climb out of its folder or name a nested one.
[[nodiscard]] bool plain_name(const std::string& s) {
    return !s.empty() && s.find_first_of("/\\") == std::string::npos && s != "." && s != "..";
}

// Only strings that start with exactly `assets/` count: load_scene resolves
// every asset path through core::resolve_project_path and the scene writers
// (save_scene, the editor, the remote handlers) emit project-relative,
// '/'-separated paths, so a `./assets/...` or backslash spelling is not a form
// the loader accepts either, and is not tied to a manifest here.
void collect_paths(const json& v, std::vector<std::string>& out, std::set<std::string>& seen,
                   std::size_t depth) {
    if (depth > 64) return;
    if (v.is_string()) {
        const std::string& s = v.get_ref<const std::string&>();
        if (s.starts_with("assets/") && s.size() <= k_max_string && seen.insert(s).second) {
            out.push_back(s);
        }
    } else if (v.is_array()) {
        for (const json& item : v) collect_paths(item, out, seen, depth + 1);
    } else if (v.is_object()) {
        for (const auto& item : v.items()) collect_paths(item.value(), out, seen, depth + 1);
    }
}

} // namespace

std::expected<AssetManifest, core::Error> read_asset_manifest(const std::filesystem::path& project_root,
                                                              const std::string& relative) {
    const auto fail = [&](const std::string& what) {
        return std::unexpected(core::Error{"asset manifest '" + relative + "': " + what});
    };
    auto bytes = core::read_confined(project_root, relative, k_max_manifest_bytes);
    if (!bytes) return fail(bytes.error().message);
    const std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    const json root = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded()) return fail("not valid JSON");

    AssetManifest out;
    out.manifest = relative;
    core::JsonFields f(root, "manifest", /*strict=*/false);
    f.string("fetch", out.fetch, k_max_string);
    const json* list = f.raw("assets");
    if (auto ok = f.finish(); !ok) return fail(ok.error().message);
    if (list == nullptr || !list->is_array()) return fail("no \"assets\" array");
    if (list->size() > k_max_assets) return fail("more than " + std::to_string(k_max_assets) + " assets");

    for (const json& entry : *list) {
        core::JsonFields e(entry, "asset", /*strict=*/false);
        std::string id;
        std::string type;
        e.string("id", id, 256).string("type", type, 32);
        const json* layer = e.raw("terrain_layer");
        if (!e.finish() || !plain_name(id)) continue; // a malformed entry names nothing
        ManifestAsset asset;
        asset.id = id;
        if (std::string folder = folder_for(type, id); !folder.empty()) asset.folders.push_back(folder);
        if (layer != nullptr) {
            core::JsonFields l(*layer, "terrain_layer", /*strict=*/false);
            std::string set;
            l.string("set", set, 256);
            if (l.finish() && plain_name(set)) asset.folders.push_back("assets/terrain/sets/" + set + "/");
        }
        if (!asset.folders.empty()) out.assets.push_back(std::move(asset));
    }
    return out;
}

std::vector<AssetManifest> find_asset_manifests(const std::filesystem::path& project_root) {
    std::vector<AssetManifest> out;
    const std::filesystem::path assets = project_root / "assets";
    std::error_code ec;
    std::vector<std::string> found;
    std::filesystem::recursive_directory_iterator it(
        assets, std::filesystem::directory_options::skip_permission_denied, ec);
    std::size_t visited = 0;
    for (const std::filesystem::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
        if (++visited > k_max_scan_entries) break;
        if (static_cast<std::size_t>(it.depth()) >= k_max_scan_depth) {
            it.disable_recursion_pending();
        }
        if (!it->is_regular_file(ec) || it->path().filename() != "assets.json") continue;
        const std::filesystem::path rel = core::relative_inside(project_root, it->path());
        if (!rel.empty()) found.push_back(core::path_to_generic_utf8(rel));
        if (found.size() >= k_max_manifests) break;
    }
    std::ranges::sort(found);
    for (const std::string& rel : found) {
        if (auto m = read_asset_manifest(project_root, rel)) out.push_back(std::move(*m));
    }
    return out;
}

std::vector<std::string> scene_asset_paths(const json& scene_document) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    collect_paths(scene_document, out, seen, 0);
    return out;
}

std::vector<ManifestRef> manifest_refs(std::span<const AssetManifest> manifests,
                                       std::span<const std::string> paths) {
    std::vector<ManifestRef> out;
    for (const std::string& path : paths) {
        for (const AssetManifest& m : manifests) {
            for (const ManifestAsset& a : m.assets) {
                const bool inside = std::ranges::any_of(
                    a.folders, [&](const std::string& folder) { return path.starts_with(folder); });
                if (inside) out.push_back({m.manifest, m.fetch, a.id, path});
            }
        }
    }
    return out;
}

std::vector<ManifestRef> missing_refs(const std::filesystem::path& project_root,
                                      std::span<const ManifestRef> refs) {
    std::vector<ManifestRef> out;
    for (const ManifestRef& r : refs) {
        auto resolved = core::resolve_project_path(project_root, r.path);
        std::error_code ec;
        if (!resolved || !std::filesystem::exists(resolved->absolute, ec)) out.push_back(r);
    }
    return out;
}

std::vector<std::string> describe_missing(std::span<const ManifestRef> missing) {
    std::map<std::string, std::vector<const ManifestRef*>> by_manifest;
    for (const ManifestRef& r : missing) by_manifest[r.manifest].push_back(&r);
    std::vector<std::string> out;
    for (const auto& [manifest, list] : by_manifest) {
        std::set<std::string> ids;
        for (const ManifestRef* r : list) ids.insert(r->asset_id);
        std::string text = std::to_string(list.size()) + " file(s) of " + std::to_string(ids.size()) +
                           " asset(s) from " + manifest + " are missing (";
        std::size_t shown = 0;
        for (const std::string& id : ids) {
            if (shown++ > 0) text += ", ";
            if (shown > 6) {
                text += "...";
                break;
            }
            text += id;
        }
        text += ")";
        const std::string& fetch = list.front()->fetch;
        text += fetch.empty() ? "; the manifest names no fetch command"
                              : "; fetch them with: " + fetch;
        out.push_back(std::move(text));
    }
    return out;
}

} // namespace engine::scene
