#pragma once

// What the asset browser does to assets (ROADMAP E2.5, docs/design/asset-db.md §6, D7):
// rename, move (drag between folders), duplicate and delete go through
// AssetDatabase as undoable commands (engine/asset_db/asset_commands.hpp), delete
// refuses while scenes or scripts reference the asset and asks before forcing,
// and a References tab lists the referrers. Private editor header; no ImGui
// types leak out except in the draw functions.

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "engine/asset_db/asset_database.hpp"
#include "engine/core/command_stack.hpp"
#include "engine/scene/asset_migrate.hpp"

namespace engine::editor {

// What the panel may use. Without a database or undo stack (or while the scene
// plays, `enabled` false) the operations are shown disabled.
struct AssetBrowserOps {
    std::shared_ptr<asset_db::AssetDatabase> db;
    core::CommandStack*                      undo = nullptr;
    bool                                     enabled = false;
    [[nodiscard]] bool available() const { return db != nullptr && undo != nullptr && enabled; }
};

// The panel's state for these operations.
struct AssetOpsState {
    std::string selected; // project-relative path of the selected file or folder ("" = none)
    bool        selected_is_dir = false;

    // Rename popup.
    std::string rename_from;
    std::string rename_name;
    bool        open_rename = false;

    // Delete confirmation, when something still references what is deleted.
    std::string                 delete_path;
    std::vector<std::string>    delete_assets;
    scene::AssetReferrers       delete_referrers;
    bool                        open_delete = false;

    // The References tab.
    bool                  show_references = false;    // select the References tab next frame
    bool                  references_visible = false; // the References tab is the current one
    std::string           refs_for;
    bool                  refs_valid = false;
    scene::AssetReferrers refs;
    std::string           refs_error;
};

// The copy's path for duplicating `rel` (a file or folder): "<stem> copy<ext>",
// "<stem> copy 2<ext>", ... the first that does not exist under `root`.
[[nodiscard]] std::string duplicate_target(const std::filesystem::path& root, const std::string& rel);

// "name.ext" typed in the rename box for the asset at `rel`: a name without an
// extension keeps the original one (a folder has none). The new project-relative
// path in the same folder, or "" for an empty name or one with a separator.
[[nodiscard]] std::string renamed_path(const std::string& rel, bool is_dir, std::string_view typed);

// Opens the rename popup for `rel` (the next draw_asset_popups shows it).
void begin_rename(AssetOpsState& state, const std::string& rel, bool is_dir);

// Each runs the operation as a command on `ops.undo` (after re-reading the
// disk) and reports a failure as a toast. They return true when the operation ran.
bool asset_move(const AssetBrowserOps& ops, const std::string& from, const std::string& to);
bool asset_duplicate(const AssetBrowserOps& ops, AssetOpsState& state, const std::string& rel);
// Deletes at once when nothing references the asset; otherwise opens the confirmation
// (`state.open_delete`). `force` skips the check (the confirmation's "Delete anyway").
bool asset_delete(const AssetBrowserOps& ops, AssetOpsState& state, const std::string& rel, bool force);

// Refreshes the References tab's data for `state.selected` when it is stale.
void refresh_references(const AssetBrowserOps& ops, AssetOpsState& state, const std::filesystem::path& root, bool force);

// ImGui: the rename popup and the delete confirmation (call once per frame inside
// the panel's window), and the References tab body.
void draw_asset_popups(const AssetBrowserOps& ops, AssetOpsState& state);
void draw_references_tab(const AssetBrowserOps& ops, AssetOpsState& state, const std::filesystem::path& root);

} // namespace engine::editor
