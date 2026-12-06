#pragma once

// The missing-assets banner (#667): when the loaded scene names files an
// asset manifest (assets.json) produces and they are not on disk, the editor
// says so on screen, naming the manifest and its fetch command, until they
// are fetched or the user dismisses it. AssetBanner is plain logic (tested
// without ImGui); draw_asset_banner() renders it.

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "engine/scene/asset_manifest.hpp"

namespace engine::editor::shell {

class EditorShell;

class AssetBanner {
public:
    static constexpr float k_refresh_s = 2.0F; // disk re-checks (a fetch since is seen)

    // Ages the check timer by `dt` and re-checks `refs` against `project_root`
    // when it is due or the refs changed. A change in what is missing re-shows
    // a dismissed banner.
    void update(float dt, const std::filesystem::path& project_root,
                std::span<const scene::ManifestRef> refs);

    [[nodiscard]] bool visible() const { return !lines_.empty() && !dismissed_; }
    // One line per manifest with missing files (scene::describe_missing).
    [[nodiscard]] const std::vector<std::string>& lines() const { return lines_; }
    // The fetch command of each manifest with missing files, in line order.
    [[nodiscard]] const std::vector<std::string>& fetch_commands() const { return fetch_; }
    void dismiss() { dismissed_ = true; }

private:
    float                    since_check_ = k_refresh_s; // check on the first update
    std::size_t              refs_seen_ = static_cast<std::size_t>(-1);
    std::vector<std::string> lines_;
    std::vector<std::string> fetch_;
    bool                     dismissed_ = false;
};

// Draws the banner (if visible) over the top of the work area.
void draw_asset_banner(EditorShell& shell);

} // namespace engine::editor::shell
