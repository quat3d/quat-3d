// Editor capture mode (QUAT_EDITOR_CAPTURE=1, S: stable screenshots): fps and
// frame-time text is a fixed placeholder and the Assets panel lists a fixture
// project, so the editor CI captures do not depend on machine speed or on the
// repository tree.

#ifdef ENGINE_EDITOR

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "editor/asset_browser.hpp"
#include "editor/shell/capture_mode.hpp"

namespace {

namespace ed = engine::editor;
namespace sh = engine::editor::shell;
namespace fs = std::filesystem;

TEST(EditorCaptureMode, TimingTextIsLiveOutsideCaptureMode) {
    const sh::CaptureMode off;
    EXPECT_FLOAT_EQ(sh::displayed_fps(off, 144.5F), 144.5F);
    EXPECT_FLOAT_EQ(sh::displayed_frame_ms(off, 7.25F), 7.25F);
}

TEST(EditorCaptureMode, TimingTextIsAFixedPlaceholderInCaptureMode) {
    const sh::CaptureMode on{.enabled = true, .asset_root = {}};
    // Whatever was measured, the same numbers come back.
    for (const float live : {0.0F, 2.1F, 60.0F, 4000.0F}) {
        EXPECT_FLOAT_EQ(sh::displayed_fps(on, live), sh::k_capture_fps);
        EXPECT_FLOAT_EQ(sh::displayed_frame_ms(on, live), sh::k_capture_frame_ms);
    }
}

TEST(EditorCaptureMode, AssetRootIsPinnedOnlyInCaptureMode) {
    const std::string project = "/project";
    const std::string fixture = "/project/tests/fixtures/editor-capture";
    EXPECT_EQ(sh::displayed_asset_root({.enabled = false, .asset_root = fixture}, project), project);
    EXPECT_EQ(sh::displayed_asset_root({.enabled = true, .asset_root = fixture}, project), fixture);
    // No fixture given: the project, never an empty path.
    EXPECT_EQ(sh::displayed_asset_root({.enabled = true, .asset_root = {}}, project), project);
}

// The fixture the CI rows list: exactly these folders, whatever the real
// assets/ tree holds. Adding an asset folder to the repository must not
// change the capture; changing the fixture is a deliberate, blessed change.
TEST(EditorCaptureMode, FixtureListingIsPinned) {
    const fs::path fixture = fs::path(QUAT_PROJECT_ROOT) / "tests" / "fixtures" / "editor-capture";
    const auto entries = ed::list_assets(fixture, "assets", "");
    std::vector<std::string> names;
    for (const auto& e : entries) {
        EXPECT_TRUE(e.is_dir) << e.name;
        names.push_back(e.name);
    }
    const std::vector<std::string> expected = {"audio", "fonts", "hdri", "meshes", "scenes", "textures"};
    EXPECT_EQ(names, expected);
}

} // namespace

#endif // ENGINE_EDITOR
