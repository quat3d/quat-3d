// load_scene and asset manifests (#667): a scene whose files come from an
// assets.json manifest (the CC0 Poly Haven showcases) says so when those files
// were never fetched. The load names the manifest and its fetch command in
// SceneLoadOptions::warnings, and Scene::manifest_refs() keeps the references
// the banner and the remote method asset.missing read.

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_io.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace s = engine::scene;
using nlohmann::json;

constexpr const char* k_manifest = "assets/showcase/x/assets.json";
constexpr const char* k_fetch = "python3 scripts/fetch-polyhaven.py assets/showcase/x/assets.json";
constexpr const char* k_tree = "assets/meshes/polyhaven/fir_tree_01/fir_tree_01.glb";

void put(const fs::path& root, const std::string& relative, const std::string& content) {
    const fs::path p = root / relative;
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc) << content;
}

void write_manifest(const fs::path& root) {
    put(root, k_manifest,
        json{{"fetch", k_fetch}, {"assets", {{{"id", "fir_tree_01"}, {"type", "model"}}}}}.dump());
}

bool any_contains(const std::vector<std::string>& lines, const std::string& needle) {
    return std::ranges::any_of(lines, [&](const std::string& l) { return l.find(needle) != std::string::npos; });
}

} // namespace

TEST(GpuSceneIoManifest, AbsentManifestAssetsAreReportedWithTheFetchCommand) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("scene-manifest");
    write_manifest(project.path());
    const json doc = {{"entities", {{{"name", "tree"}, {"mesh", {{"gltf", k_tree}}}}}}};
    put(project.path(), "scene.json", doc.dump());

    engine::asset::AssetManager assets;
    s::Scene scene;
    std::vector<std::string> warnings;
    ASSERT_OK(s::load_scene(scene, project.path() / "scene.json", g->allocator, g->transfer, assets,
                            {.project_root = project.path(), .warnings = &warnings}));

    // One line per manifest, naming it, the asset and the fetch command.
    EXPECT_TRUE(any_contains(warnings, k_manifest)) << "the manifest path";
    EXPECT_TRUE(any_contains(warnings, k_fetch)) << "the fetch command";
    EXPECT_TRUE(any_contains(warnings, "fir_tree_01")) << "the asset";

    // The references are kept (present or not) for the banner and asset.missing.
    const auto& refs = scene.manifest_refs();
    ASSERT_EQ(refs.size(), 1U);
    EXPECT_EQ(refs[0].manifest, k_manifest);
    EXPECT_EQ(refs[0].fetch, k_fetch);
    EXPECT_EQ(refs[0].asset_id, "fir_tree_01");
    EXPECT_EQ(refs[0].path, k_tree);
    EXPECT_EQ(s::missing_refs(project.path(), refs).size(), 1U) << "still absent";

    // A fetch since the load is seen without reloading the scene.
    put(project.path(), k_tree, "x");
    EXPECT_TRUE(s::missing_refs(project.path(), scene.manifest_refs()).empty());
}

TEST(GpuSceneIoManifest, ScenesWithoutManifestAssetsSayNothing) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("scene-manifest-none");
    write_manifest(project.path());
    // No `assets/...` path at all: the manifest scan is skipped.
    put(project.path(), "scene.json", json{{"entities", {{{"name", "empty"}}}}}.dump());

    engine::asset::AssetManager assets;
    s::Scene scene;
    std::vector<std::string> warnings;
    ASSERT_OK(s::load_scene(scene, project.path() / "scene.json", g->allocator, g->transfer, assets,
                            {.project_root = project.path(), .warnings = &warnings}));
    EXPECT_TRUE(scene.manifest_refs().empty());
    EXPECT_FALSE(any_contains(warnings, k_manifest));
}
