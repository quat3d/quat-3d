// Widget kit: asset-path fields (drop target + browse popup).

#include <algorithm>
#include <cctype>
#include <string>
#include <system_error>
#include <vector>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "engine/asset_db/asset_db_api.hpp"
#include "fonts.hpp"
#include "icons.hpp"
#include "metrics.hpp"
#include "widgets.hpp"

namespace engine::editor::ui {

namespace {

namespace fs = std::filesystem;

// Browse popup state: one popup is open at a time, so one cache suffices.
struct BrowseCache {
    std::vector<std::string> files; // project-relative, '/'-separated
    std::string              filter;
};
BrowseCache g_browse;

constexpr std::size_t k_max_listed_files = 4000;

[[nodiscard]] std::string to_utf8(const fs::path& p) {
    const std::u8string s = p.generic_u8string();
    return {s.begin(), s.end()};
}

[[nodiscard]] bool has_extension(const fs::path& p, std::span<const std::string_view> exts) {
    if (exts.empty()) return true;
    std::string ext = to_utf8(p.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    return std::find(exts.begin(), exts.end(), ext) != exts.end();
}

// Project files under assets/ and sample-assets/ with a matching extension.
void scan(const fs::path& root, std::span<const std::string_view> exts,
          std::vector<std::string>& out) {
    out.clear();
    for (const char* sub : {"assets", "sample-assets", "scenes"}) {
        std::error_code ec;
        fs::recursive_directory_iterator it(root / sub,
                                            fs::directory_options::skip_permission_denied, ec);
        for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (out.size() >= k_max_listed_files) return;
            if (!it->is_regular_file(ec) || !has_extension(it->path(), exts)) continue;
            out.push_back(to_utf8(it->path().lexically_relative(root)));
        }
    }
    std::sort(out.begin(), out.end());
}

// An absolute path dropped from the asset browser, made project-relative
// when it lies under the root.
[[nodiscard]] std::string relative_to_root(const fs::path& root, const std::string& dropped) {
    const fs::path p(std::u8string(dropped.begin(), dropped.end()));
    const fs::path rel = p.lexically_relative(root);
    if (!rel.empty() && *rel.begin() != "..") return to_utf8(rel);
    return dropped;
}

} // namespace

bool asset_path_missing(const fs::path& root, const std::string& path) {
    if (path.empty()) return false;
    std::error_code ec;
    if (fs::exists(root / fs::path(std::u8string(path.begin(), path.end())), ec)) return false;
    // Not on disk under that name: the database knows where an asset that moved this session is now.
    const auto db = asset_db::shared_database(root);
    return db->resolve({std::nullopt, path}).state == asset_db::Resolution::State::missing;
}

bool prop_asset(const char* text, std::string& path, const AssetSpec& spec,
                const PropOpts<std::string>& opts) {
    const bool has_reset = opts.reset.has_value() && !opts.read_only;
    const bool modified = has_reset && *opts.reset != path;
    prop_begin(text, opts.tooltip, has_reset, modified);
    bool changed = false;
    ImGui::BeginDisabled(opts.read_only);

    // [path field][browse]: the field shrinks to leave room for the button.
    const float browse_w = ImGui::GetFrameHeight();
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::SetNextItemWidth(std::max(ImGui::CalcItemWidth() - browse_w - spacing, scaled(40.0F)));
    std::string draft = path;
    // A reference whose file is gone (moved or deleted outside the database, or a GUID no
    // asset has): shown red with its last path, the browse button relinks (ROADMAP E2.5).
    const bool missing = !spec.root.empty() && asset_path_missing(spec.root, path);
    if (missing) {
        ImGui::PushStyleColor(ImGuiCol_Text, to_imvec4(tokens().error));
        ImGui::PushStyleColor(ImGuiCol_Border, to_imvec4(tokens().error));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    }
    const ImGuiInputTextFlags flags =
        spec.commit_on_enter ? ImGuiInputTextFlags_EnterReturnsTrue : ImGuiInputTextFlags_None;
    if (ImGui::InputTextWithHint("##path", "none", &draft, flags) ||
        (spec.commit_on_enter && ImGui::IsItemDeactivatedAfterEdit())) {
        if (draft != path) {
            path = std::move(draft);
            changed = true;
        }
    }
    if (missing) {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
        item_tooltip(("Missing: " + path).c_str(), "No such file in the project. Browse to pick a replacement (Relink).");
    } else if (!path.empty()) {
        item_tooltip(path.c_str(), spec.commit_on_enter ? "Enter to apply" : nullptr);
    }
    // Files dragged from the asset browser.
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(k_asset_payload, ImGuiDragDropFlags_AcceptBeforeDelivery)) {
            const std::string dropped(static_cast<const char*>(payload->Data));
            const bool ok = has_extension(fs::path(std::u8string(dropped.begin(), dropped.end())),
                                          spec.extensions);
            if (payload->IsDelivery() && ok) {
                path = relative_to_root(spec.root, dropped);
                changed = true;
            }
        }
        ImGui::EndDragDropTarget();
    }

    ImGui::SameLine(0.0F, spacing);
    if (icon_button("browse", missing ? icon::unlink : icon::folder_open,
                    missing ? "Relink: pick a replacement for the missing file" : "Browse project files")) {
        g_browse.filter.clear();
        scan(spec.root, spec.extensions, g_browse.files);
        ImGui::OpenPopup("##asset_browse");
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(scaled(320.0F), 0.0F),
                                        ImVec2(scaled(520.0F), scaled(360.0F)));
    if (ImGui::BeginPopup("##asset_browse")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        if (missing) text_colored(tokens().error, "Relink " + path);
        (void)search_field("filter", g_browse.filter, "Filter files");
        ImGui::BeginChild("##files", ImVec2(0.0F, scaled(260.0F)));
        int shown = 0;
        for (const std::string& f : g_browse.files) {
            if (!matches_filter(f, g_browse.filter)) continue;
            ++shown;
            if (ImGui::Selectable(label(icon::file, f).c_str(), f == path)) {
                path = f;
                changed = true;
                ImGui::CloseCurrentPopup();
            }
        }
        if (shown == 0) text_colored(tokens().text_disabled, "No matching files");
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    if (prop_end(has_reset, modified)) {
        path = *opts.reset;
        changed = true;
    }
    return changed;
}

} // namespace engine::editor::ui
