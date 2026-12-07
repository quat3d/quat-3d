// quat-pack and asset identity (ROADMAP E2.3, docs/design/asset-db.md D9): scene
// references by GUID are followed to the asset's current path, `.meta` files are
// never shipped, and the staged data root carries `assets.index` instead.

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "asset_db/asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/asset_index_file.hpp"
#include "engine/pack/dependencies.hpp"
#include "engine/pack/stage.hpp"
#include "engine/project/game_project.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
namespace project = engine::project;
using engine::asset_db::guid_to_string;
using quat::test::guid_n;
using quat::test::meta_text;

class PackIdentity : public ::testing::Test {
protected:
    quat::test::TempProject game{"quat_pack_identity"};
    quat::test::TempProject out{"quat_pack_identity_out"};

    void SetUp() override {
        game.write("game.json", quat::test::game_json("assets/scenes/main.json", R"("content": ["assets/extra"])"));
        // The model moved after the scene was saved: the hint names the old folder.
        game.write("assets/props/crate.gltf", R"({"buffers": [{"uri": "crate.bin"}]})");
        game.write("assets/props/crate.gltf.meta", R"({"format":1,"guid":")" + guid_to_string(guid_n(1)) +
                                                       R"(","kind":"model","import":{"lods":2}})");
        game.write("assets/props/crate.bin", "0123");
        game.write("assets/audio/theme.ogg", "ogg");
        game.write("assets/audio/theme.ogg.meta", meta_text(guid_n(2), "audio"));
        game.write("assets/extra/data.json", "{}");
        game.write("assets/extra/data.json.meta", meta_text(guid_n(3), "data"));
        game.write("assets/scenes/main.json",
                   R"({"version": 3, "entities": [
            {"name": "Crate", "mesh": {"mesh_key": "assets/props/crate.gltf#mesh0.prim0",
                                       "gltf": {"guid": ")" + guid_to_string(guid_n(1)) + R"(", "path": "assets/old/crate.gltf"}}},
            {"name": "Music", "audio_source": {"clip": {"guid": ")" + guid_to_string(guid_n(2)) + R"(", "path": "assets/audio/theme.ogg"}}}]})");
        game.write("assets/scenes/main.json.meta", meta_text(guid_n(4), "scene"));
        out.write("shaders/mesh.spv", "spv");
        out.write("shaders/mesh.json", "{}");
    }

    [[nodiscard]] engine::pack::GameFiles collect() {
        auto p = project::load_game_project(game.path());
        EXPECT_TRUE(p.has_value()) << (p ? "" : p.error().message);
        auto files = engine::pack::collect_game_files(game.path(), *p);
        EXPECT_TRUE(files.has_value()) << (files ? "" : files.error().message);
        return files ? *files : engine::pack::GameFiles{};
    }
};

TEST_F(PackIdentity, AGuidReferenceShipsTheFileWhereItIsNow) {
    const auto files = collect();
    std::vector<std::string> paths;
    for (const auto& f : files.files) paths.push_back(f.path);
    EXPECT_NE(std::find(paths.begin(), paths.end(), "assets/props/crate.gltf"), paths.end()) << "found by GUID, not by the stale hint";
    EXPECT_NE(std::find(paths.begin(), paths.end(), "assets/props/crate.bin"), paths.end());
    EXPECT_NE(std::find(paths.begin(), paths.end(), "assets/audio/theme.ogg"), paths.end());
    for (const std::string& p : paths) EXPECT_FALSE(p.ends_with(".meta")) << p << " must not ship";
}

TEST_F(PackIdentity, ABiomeModelAndTheSimWorldMapShipWhereTheirGuidsPointNow) {
    game.write("assets/trees/pine.gltf", "{}");
    game.write("assets/trees/pine.gltf.meta", meta_text(guid_n(5), "model"));
    game.write("assets/maps/arena.rtsmap", "map");
    game.write("assets/maps/arena.rtsmap.meta", meta_text(guid_n(6), "map"));
    game.write("assets/scenes/main.json",
               R"({"version": 3, "entities": [
        {"name": "Forest", "biome": {"recipes": [{"name": "pines", "gltf_path": {"guid": ")" + guid_to_string(guid_n(5)) +
                   R"(", "path": "assets/old/pine.gltf"}}]},
         "sim_world": {"map": {"guid": ")" + guid_to_string(guid_n(6)) + R"(", "path": "assets/old/arena.rtsmap"}}}]})");
    const auto files = collect();
    std::vector<std::string> paths;
    for (const auto& f : files.files) paths.push_back(f.path);
    EXPECT_NE(std::find(paths.begin(), paths.end(), "assets/trees/pine.gltf"), paths.end());
    EXPECT_NE(std::find(paths.begin(), paths.end(), "assets/maps/arena.rtsmap"), paths.end());
}

TEST_F(PackIdentity, TheCollectionCarriesTheGuidsOfWhatShips) {
    const auto files = collect();
    ASSERT_FALSE(files.assets.empty());
    const auto find = [&](const std::string& path) -> const engine::asset_db::PackagedAsset* {
        for (const auto& a : files.assets) {
            if (a.path == path) return &a;
        }
        return nullptr;
    };
    ASSERT_NE(find("assets/props/crate.gltf"), nullptr);
    EXPECT_EQ(find("assets/props/crate.gltf")->guid, guid_n(1));
    EXPECT_NE(find("assets/props/crate.gltf")->import_hash, 0U) << "the model's import settings are hashed";
    EXPECT_EQ(find("assets/audio/theme.ogg")->import_hash, 0U);
    EXPECT_NE(find("assets/extra/data.json"), nullptr) << "content roots too";
    EXPECT_NE(find("assets/scenes/main.json"), nullptr);
    EXPECT_EQ(find("assets/props/crate.bin"), nullptr) << "no meta, no record";
    EXPECT_TRUE(std::is_sorted(files.assets.begin(), files.assets.end(), [](const auto& a, const auto& b) { return a.path < b.path; }));
}

TEST_F(PackIdentity, TheStagedDataRootHasAnIndexAndNoMetas) {
    engine::pack::StageOptions o;
    o.project_root = game.path();
    auto p = project::load_game_project(game.path());
    ASSERT_OK(p);
    o.project = *p;
    o.files = collect();
    o.data_dir = out.path() / "data";
    o.shader_dir = out.path() / "shaders";
    o.target = "linux-x64";
    o.engine_version = "quat-3d test";
    auto manifest = engine::pack::stage_game_data(o);
    ASSERT_OK(manifest);
    ASSERT_TRUE(out.exists("data/assets.index"));
    for (const auto& f : manifest->files) EXPECT_FALSE(f.path.ends_with(".meta")) << f.path;
    EXPECT_FALSE(out.exists("data/assets/props/crate.gltf.meta"));
    EXPECT_FALSE(out.exists("data/assets/extra/data.json.meta"));
    EXPECT_TRUE(std::any_of(manifest->files.begin(), manifest->files.end(), [](const auto& f) { return f.path == "assets.index"; }));

    // The player's side: parse it defensively and build the database without a scan.
    const std::string text = out.read("data/assets.index");
    auto records = engine::asset_db::parse_asset_index(std::as_bytes(std::span<const char>(text.data(), text.size())));
    ASSERT_OK(records);
    engine::asset_db::AssetDatabase db(out.path() / "data");
    db.adopt(*records);
    EXPECT_EQ(db.path_of(guid_n(1)), "assets/props/crate.gltf");
    const auto res = db.resolve({guid_n(2), "assets/stale/theme.ogg"});
    EXPECT_EQ(res.state, engine::asset_db::Resolution::State::stale_hint);
    EXPECT_EQ(res.path, "assets/audio/theme.ogg");
    // Deterministic: staging again gives the same bytes.
    o.data_dir = out.path() / "data2";
    ASSERT_OK(engine::pack::stage_game_data(o));
    EXPECT_EQ(out.read("data2/assets.index"), text);
}

TEST(PackIdentityNone, AProjectWithoutMetasShipsNoIndex) {
    quat::test::TempProject game("quat_pack_nometa");
    quat::test::TempProject out("quat_pack_nometa_out");
    game.write("game.json", quat::test::game_json());
    game.write("assets/scenes/main.json", R"({"entities": [{"name": "Music", "audio_source": {"clip": "assets/audio/theme.ogg"}}]})");
    game.write("assets/audio/theme.ogg", "ogg");
    out.write("shaders/mesh.spv", "spv");
    out.write("shaders/mesh.json", "{}");
    auto p = project::load_game_project(game.path());
    ASSERT_OK(p);
    auto files = engine::pack::collect_game_files(game.path(), *p);
    ASSERT_OK(files);
    EXPECT_TRUE(files->assets.empty());
    engine::pack::StageOptions o;
    o.project_root = game.path();
    o.project = *p;
    o.files = *files;
    o.data_dir = out.path() / "data";
    o.shader_dir = out.path() / "shaders";
    o.target = "linux-x64";
    o.engine_version = "quat-3d test";
    ASSERT_OK(engine::pack::stage_game_data(o));
    EXPECT_FALSE(out.exists("data/assets.index")) << "path identity, as before";
}

} // namespace
