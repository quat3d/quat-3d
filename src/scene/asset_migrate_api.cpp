#include "engine/scene/asset_migrate_api.hpp"

#include <algorithm>

#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/scene/asset_migrate.hpp"

namespace engine::scene {

namespace {

using nlohmann::json;
using asset_db::ApiError;

constexpr std::size_t k_max_listed = 1000; // lists in a reply are capped; the totals say the rest

[[nodiscard]] std::unexpected<ApiError> invalid(std::string message) {
    return std::unexpected(ApiError{ApiError::Kind::invalid_params, std::move(message)});
}

} // namespace

std::expected<json, ApiError> asset_migrate_call(const std::filesystem::path& project_root, const json& params) {
    core::JsonFields f(params, "");
    bool             dry_run = true;
    f.boolean("dry_run", dry_run);
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    auto report = migrate_assets(project_root, MigrateOptions{dry_run, {}});
    if (!report) return std::unexpected(ApiError{ApiError::Kind::failed, report.error().message});
    json minted = json::array();
    for (std::size_t i = 0; i < std::min(report->minted.size(), k_max_listed); ++i) minted.push_back(report->minted[i]);
    json scenes = json::array();
    for (std::size_t i = 0; i < std::min(report->scenes.size(), k_max_listed); ++i) {
        const SceneMigration& s = report->scenes[i];
        scenes.push_back(json{{"path", s.path}, {"version_from", s.version_from}, {"references", s.references}});
    }
    json warnings = json::array();
    for (std::size_t i = 0; i < std::min(report->warnings.size(), k_max_listed); ++i) warnings.push_back(report->warnings[i]);
    return json{{"dry_run", report->dry_run},     {"changed", report->changed()},
                {"minted", std::move(minted)},   {"minted_total", report->minted.size()},
                {"scenes", std::move(scenes)},   {"scenes_total", report->scenes.size()},
                {"warnings", std::move(warnings)}};
}

std::expected<json, ApiError> asset_references_call(const std::filesystem::path& project_root, const json& params) {
    core::JsonFields f(params, "");
    std::string      path;
    std::string      guid_text;
    f.string("path", path, 4096).string("guid", guid_text, 64);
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
    }
    auto found = find_asset_referrers(project_root, *db, path);
    if (!found) return invalid(found.error().message);
    json scenes = json::array();
    for (const SceneReferrer& s : found->scenes) {
        json sites = json::array();
        for (std::size_t i = 0; i < std::min(s.sites.size(), k_max_listed); ++i) sites.push_back(s.sites[i]);
        scenes.push_back(json{{"scene", s.scene}, {"sites", std::move(sites)}});
    }
    json out{{"path", found->path}, {"scenes", std::move(scenes)}, {"scripts", found->scripts}};
    if (!found->guid.empty()) out["guid"] = found->guid;
    if (found->truncated) out["truncated"] = true;
    return out;
}

} // namespace engine::scene
