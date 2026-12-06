// The missing-assets banner — see asset_banner.hpp.

#include "asset_banner.hpp"

#include <algorithm>
#include <map>
#include <string>

#include <imgui.h>

#include "../ui/widgets.hpp"
#include "editor_shell.hpp"
#include "engine/scene/scene.hpp"

namespace engine::editor::shell {

void AssetBanner::update(float dt, const std::filesystem::path& project_root,
                         std::span<const scene::ManifestRef> refs) {
    since_check_ += std::max(dt, 0.0F);
    if (since_check_ < k_refresh_s && refs.size() == refs_seen_) return;
    since_check_ = 0.0F;
    refs_seen_ = refs.size();
    const auto missing = scene::missing_refs(project_root, refs);
    std::vector<std::string> lines = scene::describe_missing(missing);
    if (lines != lines_) dismissed_ = false; // something new (or gone): say it again
    lines_ = std::move(lines);
    fetch_.clear();
    std::map<std::string, std::string> by_manifest; // describe_missing's order
    for (const scene::ManifestRef& m : missing) by_manifest.emplace(m.manifest, m.fetch);
    for (const auto& [manifest, fetch] : by_manifest) fetch_.push_back(fetch);
}

void draw_asset_banner(EditorShell& shell) {
    if (!shell.has_scene()) return;
    shell.asset_banner.update(shell.ctx->dt, shell.project_root, shell.ctx->scene->manifest_refs());
    const AssetBanner& banner = shell.asset_banner;
    if (!banner.visible()) return;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5F, vp->WorkPos.y + 8.0F),
                            ImGuiCond_Always, ImVec2(0.5F, 0.0F));
    ImGui::SetNextWindowSizeConstraints(ImVec2(320.0F, 0.0F), ImVec2(vp->WorkSize.x * 0.8F, 400.0F));
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                                       ImGuiWindowFlags_AlwaysAutoResize |
                                       ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.45F, 0.28F, 0.05F, 0.94F));
    if (ImGui::Begin("##missing_assets_banner", nullptr, flags)) {
        ImGui::TextUnformatted("Missing scene assets");
        for (const std::string& line : banner.lines()) ImGui::TextWrapped("%s", line.c_str());
        if (!banner.fetch_commands().empty() && ImGui::Button("Copy fetch command")) {
            std::string all;
            for (const std::string& f : banner.fetch_commands()) {
                if (!f.empty()) all += (all.empty() ? "" : "\n") + f;
            }
            ImGui::SetClipboardText(all.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button("Dismiss")) shell.asset_banner.dismiss();
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

} // namespace engine::editor::shell
