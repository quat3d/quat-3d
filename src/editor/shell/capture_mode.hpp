#pragma once

// Capture mode (QUAT_EDITOR_CAPTURE=1, set by the CI screenshot rows of the
// editor): what a headless editor capture shows must not depend on the
// machine's speed or on what the repository holds today. Two things changed
// that, so both are pinned here:
//
//  * fps and frame-time text -- the overlay, the status bar and the Stats
//    panel -- shows a fixed placeholder (60 fps, 16.67 ms) instead of the
//    measured numbers, which differ on every run;
//  * the Assets panel lists a small fixture project instead of the live
//    repository tree, which grows each time a PR adds an asset folder.
//
// Everything else the editor draws is deterministic for a given scene, so a
// capture still shows the real UI; only these inputs are substituted.

#include <filesystem>

namespace engine::editor::shell {

struct CaptureMode {
    bool                  enabled = false;
    std::filesystem::path asset_root; // the fixture project the Assets panel lists
};

inline constexpr float k_capture_fps = 60.0F;
inline constexpr float k_capture_frame_ms = 1000.0F / 60.0F;

// The frame rate to show: `live` normally, the placeholder in capture mode.
[[nodiscard]] inline float displayed_fps(const CaptureMode& mode, float live) {
    return mode.enabled ? k_capture_fps : live;
}
// The CPU frame time (ms) to show.
[[nodiscard]] inline float displayed_frame_ms(const CaptureMode& mode, float live) {
    return mode.enabled ? k_capture_frame_ms : live;
}
// The folder the Assets panel lists: the fixture in capture mode (when it is
// set), else the project itself.
[[nodiscard]] inline const std::filesystem::path&
displayed_asset_root(const CaptureMode& mode, const std::filesystem::path& project_root) {
    return mode.enabled && !mode.asset_root.empty() ? mode.asset_root : project_root;
}

} // namespace engine::editor::shell
