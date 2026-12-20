#include "engine/prefab/prefab_api.hpp"

#include <algorithm>
#include <map>
#include <mutex>

#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::prefab {

namespace {

using asset_db::ApiError;
using nlohmann::json;

constexpr std::size_t k_max_listed_nodes = 5000; // nodes in a `resolved` answer

[[nodiscard]] std::unexpected<ApiError> invalid(std::string message) {
    return std::unexpected(ApiError{ApiError::Kind::invalid_params, std::move(message)});
}

[[nodiscard]] json diag_json(const Diagnostic& d) {
    return json{{"severity", d.severity == Diagnostic::Severity::error ? "error" : d.severity == Diagnostic::Severity::warning ? "warning" : "info"},
                {"prefab", d.prefab}, {"node", d.node}, {"message", d.message}};
}

[[nodiscard]] ApiError load_error(const core::Error& e) {
    const bool missing = e.message.find("is not in the project") != std::string::npos;
    return ApiError{missing ? ApiError::Kind::not_found : ApiError::Kind::failed, e.message};
}

} // namespace

std::shared_ptr<PrefabLibrary> shared_library(const std::filesystem::path& project_root) {
    static std::mutex                                       mutex;
    static std::map<std::string, std::shared_ptr<PrefabLibrary>> libraries;
    std::string key = core::path_to_generic_utf8(project_root.lexically_normal());
    while (key.size() > 1 && key.back() == '/') key.pop_back();
    const std::scoped_lock lock(mutex);
    auto&                  slot = libraries[key];
    if (!slot) slot = std::make_shared<PrefabLibrary>(project_root, asset_db::shared_database(project_root));
    return slot;
}

std::expected<json, ApiError> prefab_read_call(const std::filesystem::path& project_root, const json& params) {
    core::JsonFields f(params, "");
    bool             want_resolved = false;
    f.boolean("resolved", want_resolved);
    const json* prefab = f.raw("prefab");
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (prefab == nullptr) return invalid("prefab: required (a path, \"guid:<hex>\" or {guid, path})");
    auto ref = parse_prefab_ref(*prefab, "prefab");
    if (!ref) return invalid(ref.error().message);
    const auto library = shared_library(project_root);
    if (auto ok = asset_db::refresh(*library->database()); !ok) return std::unexpected(ok.error());
    auto loaded = library->load(*ref);
    if (!loaded) return std::unexpected(load_error(loaded.error()));
    json out{{"guid", loaded->ref.guid.empty() ? json(nullptr) : json(loaded->ref.guid)},
             {"path", loaded->ref.path},
             {"variant", loaded->doc.is_variant()},
             {"document", prefab_to_json(loaded->doc)}};
    if (loaded->doc.is_variant()) out["base"] = prefab_ref_to_json(*loaded->doc.base);
    // The chain and, on request, the flattened nodes: resolving reports a missing base or a cycle here.
    auto resolved = library->resolved(loaded->ref);
    if (!resolved) {
        // The document itself was readable; say what is wrong with its chain.
        out["error"] = resolved.error().message;
        if (want_resolved) return std::unexpected(ApiError{ApiError::Kind::failed, resolved.error().message});
        return out;
    }
    json chain = json::array();
    for (const ChainEntry& c : (*resolved)->chain) chain.push_back(prefab_ref_to_json(c.ref));
    out["chain"] = std::move(chain);
    if (!(*resolved)->diagnostics.empty()) {
        json diags = json::array();
        for (const Diagnostic& d : (*resolved)->diagnostics) diags.push_back(diag_json(d));
        out["diagnostics"] = std::move(diags);
    }
    if (want_resolved) {
        json nodes = json::array();
        for (std::size_t i = 0; i < (*resolved)->nodes.size() && i < k_max_listed_nodes; ++i) {
            const ResolvedNode& n = (*resolved)->nodes[i];
            json                node{{"path", n.path}, {"name", n.name}, {"components", n.components}, {"origin", n.origin}};
            if (!n.is_root) node["parent"] = n.parent_path;
            nodes.push_back(std::move(node));
        }
        json r{{"nodes", std::move(nodes)}, {"node_count", (*resolved)->nodes.size()}, {"hash", std::to_string((*resolved)->hash)}};
        if ((*resolved)->nodes.size() > k_max_listed_nodes) r["truncated"] = true;
        out["resolved"] = std::move(r);
    }
    return out;
}

std::expected<json, ApiError> prefab_create_variant_call(const std::filesystem::path& project_root, const json& params) {
    core::JsonFields f(params, "");
    std::string      path;
    f.string("path", path, 4096);
    const json* base = f.raw("base");
    const json* overrides = f.raw("overrides");
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (base == nullptr) return invalid("base: required (the prefab to derive from: a path, \"guid:<hex>\" or {guid, path})");
    if (path.empty()) return invalid("path: required (a project-relative *.prefab.json path under assets)");
    auto base_ref = parse_prefab_ref(*base, "base");
    if (!base_ref) return invalid(base_ref.error().message);
    const auto normal = asset_db::normalize_asset_path(path);
    if (!normal) return invalid("path: " + normal.error());
    if (!normal->ends_with(".prefab.json") || normal->size() <= std::string_view(".prefab.json").size()) {
        return invalid("path: a prefab file is named <name>.prefab.json");
    }
    const std::string_view top = std::string_view(*normal).substr(0, normal->find('/'));
    if (normal->find('/') == std::string::npos || std::find(asset::k_asset_roots.begin(), asset::k_asset_roots.end(), top) == asset::k_asset_roots.end()) {
        return invalid("path: a prefab lives under an asset root (assets, sample-assets or scenes), so the asset database finds it; got '" + *normal + "'");
    }
    Patch patch;
    if (overrides != nullptr) {
        auto p = parse_patch(*overrides, "overrides");
        if (!p) return invalid(p.error().message);
        patch = std::move(*p);
    }
    const auto library = shared_library(project_root);
    const auto db = library->database();
    if (auto ok = asset_db::refresh(*db); !ok) return std::unexpected(ok.error());
    if (db->snapshot()->find_path(*normal) != nullptr || db->snapshot()->is_unmanaged(*normal)) return invalid("path: '" + *normal + "' already exists");
    // The base must resolve, and the patch must apply to it, before anything is written.
    auto loaded = library->load(*base_ref);
    if (!loaded) return std::unexpected(load_error(loaded.error()));
    PrefabDoc doc;
    doc.base = loaded->ref; // canonical: the GUID and the path as they are now
    doc.patch = patch;
    {
        // Check the variant exactly as it will be resolved: its base's chain with the new patch.
        auto base_resolved = library->resolved(loaded->ref);
        if (!base_resolved) return std::unexpected(ApiError{ApiError::Kind::failed, "base: " + base_resolved.error().message});
        ResolvedPrefab copy = **base_resolved;
        if (auto ok = apply_patch(copy, patch, *normal); !ok) return invalid("overrides: " + ok.error().message);
        if (auto ok = check_components(doc, *normal); !ok) return invalid(ok.error().message);
    }
    const std::string text = write_prefab(doc);
    if (auto ok = core::write_confined(project_root, *normal, std::as_bytes(std::span<const char>(text.data(), text.size()))); !ok) {
        return std::unexpected(ApiError{ApiError::Kind::failed, "cannot write '" + *normal + "': " + ok.error().message});
    }
    auto guid = db->mint(*normal);
    if (!guid) {
        (void)core::remove_confined(project_root, *normal); // both or neither: no file without its meta
        return std::unexpected(ApiError{ApiError::Kind::failed, guid.error().message});
    }
    return json{{"guid", asset_db::guid_to_string(*guid)}, {"path", *normal}, {"base", prefab_ref_to_json(loaded->ref)}};
}

} // namespace engine::prefab
