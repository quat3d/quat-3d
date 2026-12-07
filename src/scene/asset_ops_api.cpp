#include "engine/scene/asset_ops_api.hpp"

#include <algorithm>

#include "engine/asset_db/asset_commands.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/json_fields.hpp"

namespace engine::scene {

namespace {

using asset_db::ApiError;
using nlohmann::json;

constexpr std::size_t k_max_listed = 200; // sites and assets in an answer

[[nodiscard]] std::unexpected<ApiError> invalid(std::string message) {
    return std::unexpected(ApiError{ApiError::Kind::invalid_params, std::move(message)});
}

// The error kind a database message maps to: a path or argument problem is the
// caller's to correct, anything else a failure.
[[nodiscard]] ApiError api_error(const core::Error& e) {
    const bool caller = e.message.starts_with("from:") || e.message.starts_with("to:") || e.message.starts_with("path:");
    const bool missing = e.message.find("no file or folder") != std::string::npos;
    return ApiError{missing ? ApiError::Kind::not_found : caller ? ApiError::Kind::invalid_params : ApiError::Kind::failed, e.message};
}

[[nodiscard]] json moved_json(const std::vector<asset_db::AssetDatabase::Moved>& moved) {
    json out = json::array();
    for (std::size_t i = 0; i < moved.size() && i < k_max_listed; ++i) {
        const auto& m = moved[i];
        out.push_back(json{{"guid", m.guid ? json(asset_db::guid_to_string(*m.guid)) : json(nullptr)},
                           {"from", m.from},
                           {"to", m.to}});
    }
    return out;
}

} // namespace

std::vector<std::string> assets_at(const asset_db::AssetDatabase& db, const std::string& path) {
    std::vector<std::string> out;
    const auto               index = db.snapshot();
    const std::string        prefix = path + "/";
    for (const asset_db::IndexEntry& e : index->entries()) {
        if (e.path == path || e.path.starts_with(prefix)) out.push_back(e.path);
    }
    if (out.empty()) out.push_back(path); // an unmanaged file or plain folder: referenced by path only
    return out;
}

std::expected<json, ApiError> asset_move_call(const std::filesystem::path& project_root, const json& params) {
    core::JsonFields f(params, "");
    std::string      from;
    std::string      to;
    f.string("from", from, 4096).string("to", to, 4096);
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (from.empty() || to.empty()) return invalid("give 'from' and 'to': project-relative paths of a file or folder");
    const auto db = asset_db::shared_database(project_root);
    if (auto ok = asset_db::refresh(*db); !ok) return std::unexpected(ok.error());
    auto moved = db->move(from, to);
    if (!moved) return std::unexpected(api_error(moved.error()));
    return json{{"moved", moved_json(*moved)}, {"moved_total", moved->size()}};
}

std::expected<json, ApiError> asset_duplicate_call(const std::filesystem::path& project_root, const json& params) {
    core::JsonFields f(params, "");
    std::string      from;
    std::string      to;
    f.string("from", from, 4096).string("to", to, 4096);
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (from.empty() || to.empty()) return invalid("give 'from' and 'to': project-relative paths of a file or folder");
    const auto db = asset_db::shared_database(project_root);
    if (auto ok = asset_db::refresh(*db); !ok) return std::unexpected(ok.error());
    auto made = db->duplicate(from, to);
    if (!made) return std::unexpected(api_error(made.error()));
    return json{{"created", moved_json(*made)}, {"created_total", made->size()}};
}

std::expected<json, ApiError> asset_delete_call(const std::filesystem::path& project_root, const json& params) {
    core::JsonFields f(params, "");
    std::string      path;
    std::string      guid_text;
    bool             force = false;
    f.string("path", path, 4096).string("guid", guid_text, 64).boolean("force", force);
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    if (path.empty() == guid_text.empty()) return invalid("give exactly one of 'path' and 'guid'");
    const auto db = asset_db::shared_database(project_root);
    if (auto ok = asset_db::refresh(*db); !ok) return std::unexpected(ok.error());
    if (!guid_text.empty()) {
        const auto guid = asset_db::guid_from_string(guid_text, /*lenient=*/true);
        if (!guid) return invalid("guid: expected 32 hex digits");
        const auto where = db->path_of(*guid);
        if (!where) return std::unexpected(ApiError{ApiError::Kind::not_found, "guid: no asset has GUID " + asset_db::guid_to_string(*guid)});
        path = *where;
    } else {
        auto normal = asset_db::normalize_asset_path(path);
        if (!normal) return invalid("path: " + normal.error());
        path = std::move(*normal);
    }
    const std::vector<std::string> assets = assets_at(*db, path);
    json                           listed = json::array();
    for (std::size_t i = 0; i < assets.size() && i < k_max_listed; ++i) {
        const auto g = db->guid_of(assets[i]);
        listed.push_back(json{{"guid", g ? json(asset_db::guid_to_string(*g)) : json(nullptr)}, {"path", assets[i]}});
    }
    auto referrers = find_referrers_of_any(project_root, *db, assets);
    if (!referrers) return std::unexpected(ApiError{ApiError::Kind::failed, referrers.error().message});
    // The assets inside a folder reference each other through scenes living there too; those scenes
    // are deleted with it and are no referrers worth refusing for.
    std::erase_if(referrers->scenes, [&](const SceneReferrer& s) { return s.scene == path || s.scene.starts_with(path + "/"); });
    std::erase_if(referrers->scripts, [&](const std::string& s) { return s == path || s.starts_with(path + "/"); });
    const bool outside = !referrers->scenes.empty() || !referrers->scripts.empty();
    json by = json::object();
    {
        json scenes = json::array();
        for (const SceneReferrer& s : referrers->scenes) {
            json sites = json::array();
            for (std::size_t i = 0; i < std::min(s.sites.size(), k_max_listed); ++i) sites.push_back(s.sites[i]);
            scenes.push_back(json{{"scene", s.scene}, {"sites", std::move(sites)}});
        }
        by = json{{"scenes", std::move(scenes)}, {"scripts", referrers->scripts}};
        if (referrers->truncated) by["truncated"] = true;
    }
    if (outside && !force) {
        return json{{"deleted", false},
                    {"path", path},
                    {"assets", std::move(listed)},
                    {"referenced_by", std::move(by)},
                    {"note", "still referenced; deleting would leave missing references. Pass force: true to delete anyway."}};
    }
    const std::string trash_id = asset_db::new_trash_id();
    auto              gone = db->trash(path, trash_id);
    if (!gone) return std::unexpected(api_error(gone.error()));
    json out{{"deleted", true}, {"path", path}, {"assets", std::move(listed)}, {"trash", trash_id}};
    if (outside) out["referenced_by"] = std::move(by);
    return out;
}

} // namespace engine::scene
