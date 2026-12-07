#include "asset_browser_ops.hpp"

#include <algorithm>
#include <system_error>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "engine/asset_db/asset_commands.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/asset_ops_api.hpp"
#include "ui/fonts.hpp"
#include "ui/icons.hpp"
#include "ui/metrics.hpp"
#include "ui/toasts.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t k_max_shown = 40; // referrers listed in the UI

[[nodiscard]] std::string generic(const fs::path& p) { return core::path_to_generic_utf8(p); }

[[nodiscard]] std::string leaf(const std::string& rel) { return core::path_to_utf8(core::path_from_utf8(rel).filename()); }

// Re-reads the disk, so a file added or moved outside the editor is known.
[[nodiscard]] bool refreshed(const AssetBrowserOps& ops) {
    if (auto ok = asset_db::refresh(*ops.db); !ok) {
        ui::notify(ui::ToastKind::error, "Asset database: " + ok.error().message);
        return false;
    }
    return true;
}

[[nodiscard]] bool run(const AssetBrowserOps& ops, std::unique_ptr<core::Command> command, const std::string& success) {
    if (auto ok = ops.undo->execute(std::move(command)); !ok) {
        ui::notify(ui::ToastKind::error, ok.error().message, 8.0F);
        return false;
    }
    if (!success.empty()) ui::notify(ui::ToastKind::info, success);
    return true;
}

} // namespace

std::string duplicate_target(const fs::path& root, const std::string& rel) {
    const fs::path   p = core::path_from_utf8(rel);
    const std::string parent = generic(p.parent_path());
    const std::string stem = core::path_to_utf8(p.stem());
    const std::string ext = core::path_to_utf8(p.extension());
    std::error_code   ec;
    for (int n = 1; n < 1000; ++n) {
        const std::string name = stem + (n == 1 ? " copy" : " copy " + std::to_string(n)) + ext;
        const std::string candidate = parent.empty() ? name : parent + "/" + name;
        if (!fs::exists(root / core::path_from_utf8(candidate), ec)) return candidate;
    }
    return rel + " copy";
}

std::string renamed_path(const std::string& rel, bool is_dir, std::string_view typed) {
    std::string name(typed);
    while (!name.empty() && (name.front() == ' ')) name.erase(name.begin());
    while (!name.empty() && (name.back() == ' ')) name.pop_back();
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
        name.find('\\') != std::string::npos || name.front() == '.') {
        return {};
    }
    const fs::path p = core::path_from_utf8(rel);
    if (!is_dir && !fs::path(name).has_extension()) name += core::path_to_utf8(p.extension());
    const std::string parent = generic(p.parent_path());
    return parent.empty() ? name : parent + "/" + name;
}

void begin_rename(AssetOpsState& state, const std::string& rel, bool is_dir) {
    state.rename_from = rel;
    state.selected = rel;
    state.selected_is_dir = is_dir;
    // The name without its extension is what is usually changed.
    const std::string name = leaf(rel);
    state.rename_name = is_dir ? name : core::path_to_utf8(core::path_from_utf8(rel).stem());
    state.open_rename = true;
}

bool asset_move(const AssetBrowserOps& ops, const std::string& from, const std::string& to) {
    if (!ops.available() || from == to || !refreshed(ops)) return false;
    return run(ops, asset_db::make_move_command(ops.db, from, to), "");
}

bool asset_duplicate(const AssetBrowserOps& ops, AssetOpsState& state, const std::string& rel) {
    if (!ops.available() || !refreshed(ops)) return false;
    const std::string to = duplicate_target(ops.db->project_root(), rel);
    if (!run(ops, asset_db::make_duplicate_command(ops.db, rel, to), "Duplicated " + leaf(rel) + " (Ctrl+Z undoes it)")) return false;
    state.selected = to;
    return true;
}

bool asset_delete(const AssetBrowserOps& ops, AssetOpsState& state, const std::string& rel, bool force) {
    if (!ops.available() || !refreshed(ops)) return false;
    if (!force) {
        std::vector<std::string> assets = scene::assets_at(*ops.db, rel);
        auto                     found = scene::find_referrers_of_any(ops.db->project_root(), *ops.db, assets);
        if (!found) { // cannot tell what references it: do not delete
            ui::notify(ui::ToastKind::error, "Not deleted: the referrer search failed (" + found.error().message + ")", 8.0F);
            return false;
        }
        {
            // What lives inside a deleted folder does not count against it.
            std::erase_if(found->scenes, [&](const scene::SceneReferrer& s) { return s.scene == rel || s.scene.starts_with(rel + "/"); });
            std::erase_if(found->scripts, [&](const std::string& s) { return s == rel || s.starts_with(rel + "/"); });
            if (!found->scenes.empty() || !found->scripts.empty()) {
                state.delete_path = rel;
                state.delete_assets = std::move(assets);
                state.delete_referrers = std::move(*found);
                state.open_delete = true;
                return false;
            }
        }
    }
    if (!run(ops, asset_db::make_delete_command(ops.db, rel), "Deleted " + leaf(rel) + " (Ctrl+Z undoes it)")) return false;
    if (state.selected == rel || state.selected.starts_with(rel + "/")) state.selected.clear();
    return true;
}

void refresh_references(const AssetBrowserOps& ops, AssetOpsState& state, bool force) {
    if (state.selected.empty() || ops.db == nullptr) {
        state.refs_valid = false;
        return;
    }
    if (!force && state.refs_valid && state.refs_for == state.selected) return;
    state.refs_for = state.selected;
    state.refs_error.clear();
    state.refs = {};
    if (!refreshed(ops)) {
        state.refs_valid = false;
        return;
    }
    auto found = scene::find_referrers_of_any(ops.db->project_root(), *ops.db, scene::assets_at(*ops.db, state.selected));
    if (found) {
        state.refs = std::move(*found);
    } else {
        state.refs_error = found.error().message;
    }
    state.refs_valid = true;
}

namespace {

void list_referrers(const scene::AssetReferrers& r) {
    const ui::Theme& t = ui::tokens();
    std::size_t      shown = 0;
    for (const scene::SceneReferrer& s : r.scenes) {
        ImGui::AlignTextToFramePadding();
        ui::text_colored(t.accent_text, ui::ic(icon::file_json));
        ImGui::SameLine();
        ImGui::TextUnformatted(s.scene.c_str());
        for (const std::string& site : s.sites) {
            if (++shown > k_max_shown) break;
            ImGui::Indent(ui::scaled(16.0F));
            ui::text_secondary(site);
            ImGui::Unindent(ui::scaled(16.0F));
        }
    }
    for (const std::string& script : r.scripts) {
        ImGui::AlignTextToFramePadding();
        ui::text_colored(t.info, ui::ic(icon::file_code));
        ImGui::SameLine();
        ImGui::TextUnformatted(script.c_str());
        ImGui::SameLine();
        ui::text_secondary("names it in a string");
    }
    if (shown > k_max_shown) ui::text_secondary("... and more");
    if (r.truncated) ui::text_secondary("The search stopped at its limits; there may be more.");
}

} // namespace

void draw_asset_popups(const AssetBrowserOps& ops, AssetOpsState& state) {
    if (state.open_rename) {
        ImGui::OpenPopup("##asset_rename");
        state.open_rename = false;
    }
    if (ImGui::BeginPopup("##asset_rename")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ui::text_secondary("Rename " + leaf(state.rename_from));
        const bool enter = ImGui::InputText("##name", &state.rename_name, ImGuiInputTextFlags_EnterReturnsTrue);
        const std::string to = renamed_path(state.rename_from, state.selected_is_dir, state.rename_name);
        const bool can = !to.empty() && to != state.rename_from;
        ImGui::BeginDisabled(!can);
        if (ui::button("Rename", ui::ButtonKind::primary) || (enter && can)) {
            (void)asset_move(ops, state.rename_from, to);
            if (state.selected == state.rename_from) state.selected = to;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ui::button("Cancel")) ImGui::CloseCurrentPopup();
        if (!state.rename_name.empty() && to.empty()) ui::text_colored(ui::tokens().error, "A name without slashes, not starting with a dot");
        ImGui::EndPopup();
    }

    if (state.open_delete) {
        ImGui::OpenPopup("Delete referenced asset?");
        state.open_delete = false;
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(ui::scaled(420.0F), 0.0F), ImVec2(ui::scaled(640.0F), ui::scaled(520.0F)));
    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("Delete referenced asset?", nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("%s is still referenced:", state.delete_path.c_str());
        ImGui::BeginChild("##referrers", ImVec2(0.0F, ui::scaled(180.0F)), ImGuiChildFlags_Borders);
        list_referrers(state.delete_referrers);
        ImGui::EndChild();
        ui::text_secondary("Deleting anyway leaves those references missing (red fields); undo brings the file back.");
        if (ui::button("Delete anyway", ui::ButtonKind::danger)) {
            const std::string path = state.delete_path;
            (void)asset_delete(ops, state, path, true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void draw_references_tab(const AssetBrowserOps& ops, AssetOpsState& state) {
    refresh_references(ops, state, false);
    if (state.selected.empty()) {
        (void)ui::empty_state(icon::link, "Nothing selected", "Select an asset in the Files tab to see what references it.");
        return;
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(state.selected.c_str());
    if (!state.refs.guid.empty()) {
        ImGui::SameLine();
        ui::FontScope mono(ui::FontRole::mono);
        ui::text_secondary(state.refs.guid);
    }
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
    if (ui::icon_button("refresh_refs", icon::refresh_cw, "Search the scenes and scripts again")) refresh_references(ops, state, true);
    ImGui::Separator();
    if (!state.refs_error.empty()) {
        ui::text_colored(ui::tokens().error, state.refs_error);
    } else if (state.refs.scenes.empty() && state.refs.scripts.empty()) {
        (void)ui::empty_state(icon::link, "Not referenced", "No scene or script names this asset.");
    } else {
        ImGui::BeginChild("##refs_list");
        list_referrers(state.refs);
        ImGui::EndChild();
    }
}

} // namespace engine::editor
