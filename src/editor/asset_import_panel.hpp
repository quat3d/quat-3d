#pragma once

// The Inspector's Import section for the asset selected in the Assets panel (ROADMAP
// E2.5, docs/design/asset-db.md §6): the kind's settings (the schema of
// engine/asset_db/import_settings.hpp) on the property-grid kit, a stale badge for a
// model's cooked file, and a Reimport button that re-cooks it as a background job.
// A change is one undoable step (the .meta before and after). Private editor header.

#include <chrono>
#include <memory>
#include <string>
#include <variant>

#include <nlohmann/json.hpp>

#include "asset_browser_ops.hpp"
#include "engine/asset_db/import_settings.hpp"

namespace engine::editor {

struct AssetImportState {
    std::string    path;  // the asset the data below is for ("" = none)
    std::string    error; // why it could not be read
    nlohmann::json info;  // asset.info's answer (guid, kind, cook, stale, ...)
    nlohmann::json stored; // the overrides in the .meta now
    std::variant<std::monostate, asset_db::TextureImport, asset_db::ModelImport, asset_db::HdriImport, asset_db::AudioImport>
                  draft; // the settings being edited
    bool          editing = false; // a widget changed the draft and is not released yet
    std::string   job;             // the re-cook job (asset.cook_job) of this asset, "" = none
    std::chrono::steady_clock::time_point fetched{};
};

// The undoable step that sets the overrides of `rel` to `after` (and back to `before`),
// through asset.set_import. Exposed for the panel and its tests.
[[nodiscard]] std::unique_ptr<core::Command> make_import_command(const AssetBrowserOps& ops, const std::string& rel,
                                                                 const nlohmann::json& before, const nlohmann::json& after);

// Draws the section for `rel` (project-relative file) and nothing when it has no import
// settings. Returns true when it drew something.
bool draw_asset_import(const AssetBrowserOps& ops, AssetImportState& state, const std::string& rel);

} // namespace engine::editor
