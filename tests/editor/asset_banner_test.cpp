// The editor's missing-assets banner logic (#667): what it says, when it
// re-checks, and when a dismissed banner comes back.

#ifdef ENGINE_EDITOR

#include <filesystem>
#include <fstream>
#include <vector>

#include <gtest/gtest.h>

#include "editor/shell/asset_banner.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace sh = engine::editor::shell;
namespace s = engine::scene;
namespace fs = std::filesystem;

std::vector<s::ManifestRef> refs() {
    return {{"assets/showcase/x/assets.json", "python3 fetch.py m.json", "oak",
             "assets/meshes/polyhaven/oak/oak.glb"}};
}

} // namespace

TEST(AssetBanner, NamesTheManifestAndFetchCommandUntilTheFilesAppear) {
    quat::test::TempDir project{"asset-banner"};
    sh::AssetBanner banner;
    const auto r = refs();
    banner.update(0.0F, project.path(), r);
    ASSERT_TRUE(banner.visible());
    ASSERT_EQ(banner.lines().size(), 1U);
    EXPECT_NE(banner.lines()[0].find("assets/showcase/x/assets.json"), std::string::npos);
    EXPECT_NE(banner.lines()[0].find("python3 fetch.py m.json"), std::string::npos);
    EXPECT_EQ(banner.fetch_commands(), std::vector<std::string>{"python3 fetch.py m.json"});

    // The fetch ran: seen at the next re-check, not before.
    fs::create_directories(project.path() / "assets/meshes/polyhaven/oak");
    std::ofstream(project.path() / "assets/meshes/polyhaven/oak/oak.glb") << "x";
    banner.update(0.1F, project.path(), r);
    EXPECT_TRUE(banner.visible()) << "not re-checked yet";
    banner.update(sh::AssetBanner::k_refresh_s, project.path(), r);
    EXPECT_FALSE(banner.visible());
}

TEST(AssetBanner, ADismissedBannerStaysHiddenUntilWhatIsMissingChanges) {
    quat::test::TempDir project{"asset-banner"};
    sh::AssetBanner banner;
    auto r = refs();
    banner.update(0.0F, project.path(), r);
    banner.dismiss();
    EXPECT_FALSE(banner.visible());
    banner.update(sh::AssetBanner::k_refresh_s, project.path(), r);
    EXPECT_FALSE(banner.visible()) << "the same files are still missing";
    r.push_back({"assets/showcase/x/assets.json", "python3 fetch.py m.json", "elm",
                 "assets/meshes/polyhaven/elm/elm.glb"});
    banner.update(0.0F, project.path(), r); // a new scene: the refs changed
    EXPECT_TRUE(banner.visible());
}

TEST(AssetBanner, ASceneWithNoManifestAssetsShowsNothing) {
    quat::test::TempDir project{"asset-banner"};
    sh::AssetBanner banner;
    banner.update(10.0F, project.path(), {});
    EXPECT_FALSE(banner.visible());
    EXPECT_TRUE(banner.lines().empty());
}

#endif // ENGINE_EDITOR
