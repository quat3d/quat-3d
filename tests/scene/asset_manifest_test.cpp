// Asset manifests (#667): a scene that names files an assets.json produces,
// on a checkout that never ran its fetch command, reports them missing with
// that command.

#include <filesystem>
#include <fstream>
#include <string>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/asset_manifest.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace s = engine::scene;
namespace fs = std::filesystem;
using nlohmann::json;
using quat::test::TempDir;

constexpr const char* k_fetch = "python3 scripts/fetch-polyhaven.py assets/showcase/x/assets.json";

class AssetManifestFiles : public ::testing::Test {
protected:
    TempDir project{"asset-manifest"};

    void put(const std::string& relative, const std::string& content = "x") {
        const fs::path p = project.path() / relative;
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary | std::ios::trunc) << content;
    }
    void manifest() {
        put("assets/showcase/x/assets.json", json{{"fetch", k_fetch},
                                                  {"assets",
                                                   {{{"id", "fir_tree_01"}, {"type", "model"}},
                                                    {{"id", "forest_leaves_04"}, {"type", "texture"},
                                                     {"terrain_layer", {{"set", "grass"}}}},
                                                    {{"id", "spaichingen_hill"}, {"type", "hdri"}},
                                                    {{"id", "../escape"}, {"type", "model"}},
                                                    {{"type", "model"}}}}}
                                                   .dump());
    }
    static json scene_with(const std::vector<std::string>& paths) {
        json entities = json::array();
        for (const std::string& p : paths) entities.push_back({{"mesh", {{"gltf", p}}}});
        return {{"entities", entities}, {"environment", {{"hdri", "assets/hdri/polyhaven/spaichingen_hill/x.hdr"}}}};
    }
};

} // namespace

TEST_F(AssetManifestFiles, ReadsTheFetchCommandAndWhereEachAssetLands) {
    manifest();
    auto m = s::read_asset_manifest(project.path(), "assets/showcase/x/assets.json");
    ASSERT_TRUE(m.has_value()) << m.error().message;
    EXPECT_EQ(m->fetch, k_fetch);
    ASSERT_EQ(m->assets.size(), 3U) << "an id that climbs out of its folder, or none, names nothing";
    EXPECT_EQ(m->assets[0].folders, std::vector<std::string>{"assets/meshes/polyhaven/fir_tree_01/"});
    EXPECT_EQ(m->assets[1].folders,
              (std::vector<std::string>{"assets/textures/polyhaven/forest_leaves_04/",
                                        "assets/terrain/sets/grass/"}));
    EXPECT_EQ(m->assets[2].folders, std::vector<std::string>{"assets/hdri/polyhaven/spaichingen_hill/"});
}

TEST_F(AssetManifestFiles, RefusesMalformedManifests) {
    put("assets/a/assets.json", "{not json");
    put("assets/b/assets.json", R"({"fetch": 3, "assets": []})");
    put("assets/c/assets.json", R"({"fetch": "x"})");
    EXPECT_FALSE(s::read_asset_manifest(project.path(), "assets/a/assets.json").has_value());
    EXPECT_FALSE(s::read_asset_manifest(project.path(), "assets/b/assets.json").has_value());
    EXPECT_FALSE(s::read_asset_manifest(project.path(), "assets/c/assets.json").has_value());
    EXPECT_FALSE(s::read_asset_manifest(project.path(), "assets/none/assets.json").has_value());
    EXPECT_FALSE(s::read_asset_manifest(project.path(), "../outside/assets.json").has_value());
    EXPECT_TRUE(s::find_asset_manifests(project.path()).empty()) << "unreadable manifests are skipped";
}

// The acceptance of #667: a scene whose manifest assets are absent reports
// them, with the manifest and its fetch command.
TEST_F(AssetManifestFiles, AMissingAssetIsReportedWithTheFetchCommand) {
    manifest();
    const json scene = scene_with({"assets/meshes/polyhaven/fir_tree_01/fir_tree_01.glb",
                                   "assets/meshes/polyhaven/fir_tree_01/fir_tree_01_far.glb",
                                   "assets/meshes/handmade/crate.glb"});
    const auto manifests = s::find_asset_manifests(project.path());
    ASSERT_EQ(manifests.size(), 1U);
    const auto paths = s::scene_asset_paths(scene);
    const auto refs = s::manifest_refs(manifests, paths);
    ASSERT_EQ(refs.size(), 3U) << "two model files and the hdri; the hand-made crate is not a manifest asset";
    const auto missing = s::missing_refs(project.path(), refs);
    ASSERT_EQ(missing.size(), 3U);
    EXPECT_EQ(missing[0].manifest, "assets/showcase/x/assets.json");
    EXPECT_EQ(missing[0].asset_id, "fir_tree_01");
    EXPECT_EQ(missing[0].fetch, k_fetch);
    const auto lines = s::describe_missing(missing);
    ASSERT_EQ(lines.size(), 1U) << "one line per manifest";
    EXPECT_NE(lines[0].find("assets/showcase/x/assets.json"), std::string::npos) << lines[0];
    EXPECT_NE(lines[0].find("fir_tree_01"), std::string::npos) << lines[0];
    EXPECT_NE(lines[0].find(k_fetch), std::string::npos) << lines[0];
}

TEST_F(AssetManifestFiles, FetchedAssetsAreNoLongerMissing) {
    manifest();
    put("assets/meshes/polyhaven/fir_tree_01/fir_tree_01.glb");
    put("assets/hdri/polyhaven/spaichingen_hill/x.hdr");
    const auto manifests = s::find_asset_manifests(project.path());
    const auto refs = s::manifest_refs(
        manifests, s::scene_asset_paths(scene_with({"assets/meshes/polyhaven/fir_tree_01/fir_tree_01.glb"})));
    EXPECT_EQ(refs.size(), 2U);
    EXPECT_TRUE(s::missing_refs(project.path(), refs).empty());
    EXPECT_TRUE(s::describe_missing({}).empty());
}

TEST_F(AssetManifestFiles, ScenesWithoutManifestAssetsReportNothing) {
    manifest();
    const auto manifests = s::find_asset_manifests(project.path());
    const json scene = {{"entities", json::array({{{"mesh", {{"gltf", "assets/meshes/crate.glb"}}}}})}};
    EXPECT_TRUE(s::manifest_refs(manifests, s::scene_asset_paths(scene)).empty());
    EXPECT_TRUE(s::manifest_refs({}, s::scene_asset_paths(scene_with({"assets/meshes/polyhaven/a/b.glb"}))).empty())
        << "no manifests: nothing is tied to one";
}

TEST_F(AssetManifestFiles, ASceneAssetPathStaysInsideTheProject) {
    manifest();
    const auto manifests = s::find_asset_manifests(project.path());
    const json scene = scene_with({"assets/meshes/polyhaven/fir_tree_01/../../../../../etc/passwd"});
    const auto refs = s::manifest_refs(manifests, s::scene_asset_paths(scene));
    const auto missing = s::missing_refs(project.path(), refs);
    EXPECT_EQ(missing.size(), refs.size()) << "a path that climbs out of the project is never present";
}

// The two shipped showcase scenes are tied to their manifests: every file of
// theirs that a manifest produces is found, so a checkout that never fetched
// them reports each (and one that did reports none).
TEST(AssetManifestShowcase, TheShippedScenesNameTheirManifestsAssets) {
    const fs::path root = QUAT_PROJECT_ROOT;
    const auto manifests = s::find_asset_manifests(root);
    ASSERT_GE(manifests.size(), 2U);
    for (const auto& [scene_file, manifest, min_files] :
         {std::tuple{"assets/scenes/cinematic_forest.json", "assets/showcase/cinematic/assets.json", 10U},
          std::tuple{"assets/scenes/parallax_courtyard.json", "assets/showcase/parallax/assets.json", 2U}}) {
        SCOPED_TRACE(scene_file);
        std::ifstream in(root / scene_file);
        ASSERT_TRUE(in.good());
        const json doc = json::parse(in, nullptr, /*allow_exceptions=*/false);
        ASSERT_FALSE(doc.is_discarded());
        const auto refs = s::manifest_refs(manifests, s::scene_asset_paths(doc));
        ASSERT_GE(refs.size(), min_files);
        for (const auto& r : refs) {
            EXPECT_EQ(r.manifest, manifest);
            EXPECT_TRUE(r.fetch.starts_with("python3 scripts/fetch-polyhaven.py " + std::string(manifest)))
                << r.fetch;
        }
        // Whatever is absent here is described with the fetch command.
        const auto missing = s::missing_refs(root, refs);
        for (const std::string& line : s::describe_missing(missing)) {
            EXPECT_NE(line.find(manifest), std::string::npos) << line;
            EXPECT_NE(line.find("fetch them with: python3 scripts/fetch-polyhaven.py"), std::string::npos)
                << line;
        }
    }
}
