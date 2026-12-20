// quat-pack follows prefab references (ROADMAP E3.1, docs/design/prefabs.md §5): a prefab in a
// content root ships with its variant base, its nested prefabs and every asset its component
// bodies (and its patches) name; a missing one is an error naming the prefab and the node.

#include <algorithm>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "asset_db/asset_db_support.hpp"
#include "engine/asset_db/asset_index_file.hpp"
#include "engine/pack/dependencies.hpp"
#include "engine/project/game_project.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace project = engine::project;
using quat::test::guid_n;
using quat::test::meta_text;

[[nodiscard]] std::string g(std::uint64_t n) { return engine::asset_db::guid_to_string(guid_n(n)); }

struct Game {
    quat::test::TempProject game{"quat_prefab_pack"};
    Game() {
        game.write("game.json", quat::test::game_json("assets/scenes/main.json", R"("content": ["assets/units"])"));
        game.write("assets/scenes/main.json", R"({"version": 3, "entities": []})");
        game.write("assets/props/crate.gltf", R"({"buffers": [{"uri": "crate.bin"}]})");
        game.write("assets/props/crate.bin", "bin");
        game.write("assets/props/crate.gltf.meta", meta_text(guid_n(1), "model"));
        game.write("assets/audio/boots.ogg", "ogg");
        game.write("assets/audio/boots.ogg.meta", meta_text(guid_n(2), "audio"));
        game.write("assets/audio/vet.ogg", "ogg");
        game.write("assets/models/chevron.gltf", "{}");
        game.write("assets/models/chevron.gltf.meta", meta_text(guid_n(3), "model"));
        // The unit: a mesh and a nested prefab (the rifle, which has its own sound).
        game.write("assets/units/unit.prefab.json", R"({"format": 1, "nodes": [
          {"id": "a1b2c3d4", "parent": null, "name": "Unit", "components": {"mesh": {"gltf": {"guid": ")" + g(1) + R"(", "path": "assets/old/crate.gltf"}}}},
          {"id": "d4b0be09", "parent": "a1b2c3d4", "name": "Rifle", "prefab": {"guid": ")" + g(11) + R"(", "path": "assets/units/props/rifle.prefab.json"}}]})");
        game.write("assets/units/unit.prefab.json.meta", meta_text(guid_n(10), "prefab"));
        game.write("assets/units/props/rifle.prefab.json", R"({"format": 1, "nodes": [
          {"id": "b0000001", "parent": null, "name": "Rifle", "components": {"audio_source": {"clip": "assets/audio/boots.ogg"}}}]})");
        game.write("assets/units/props/rifle.prefab.json.meta", meta_text(guid_n(11), "prefab"));
        // A variant whose patch adds a mesh and sets an audio clip, in another folder: found by its base GUID.
        game.write("assets/variants/vet.prefab.json", R"({"format": 1, "base": {"guid": ")" + g(10) + R"(", "path": "assets/units/unit.prefab.json"},
          "added": [{"id": "11ee00b1", "parent": "", "name": "Chevron", "components": {"mesh": {"gltf": "assets/models/chevron.gltf"}}}],
          "overrides": {"": {"add": {"audio_source": {"clip": "assets/audio/vet.ogg"}}}}})");
        game.write("assets/variants/vet.prefab.json.meta", meta_text(guid_n(12), "prefab"));
    }
    [[nodiscard]] std::expected<engine::pack::GameFiles, engine::core::Error> collect() {
        auto p = project::load_game_project(game.path());
        EXPECT_TRUE(p.has_value()) << (p ? "" : p.error().message);
        return engine::pack::collect_game_files(game.path(), *p);
    }
};

[[nodiscard]] bool has(const engine::pack::GameFiles& files, const std::string& path) {
    return std::any_of(files.files.begin(), files.files.end(), [&](const auto& f) { return f.path == path; });
}

TEST(PrefabPack, APrefabShipsWithItsNestedPrefabsItsBaseAndWhatItsBodiesName) {
    Game g1;
    // The variant lives outside the content root: it is not shipped by itself, but a unit in the root is.
    g1.game.write("assets/units/elite.prefab.json", R"({"format": 1, "base": "guid:)" + g(12) + R"("})");
    g1.game.write("assets/units/elite.prefab.json.meta", meta_text(guid_n(13), "prefab"));
    auto files = g1.collect();
    ASSERT_TRUE(files.has_value()) << files.error().message;
    EXPECT_TRUE(has(*files, "assets/units/unit.prefab.json"));
    EXPECT_TRUE(has(*files, "assets/units/props/rifle.prefab.json")) << "a nested prefab";
    EXPECT_TRUE(has(*files, "assets/units/elite.prefab.json"));
    EXPECT_TRUE(has(*files, "assets/variants/vet.prefab.json")) << "the base of a variant, found by GUID, outside the content root";
    EXPECT_TRUE(has(*files, "assets/props/crate.gltf")) << "a body's AssetRef, found by GUID: the hint names assets/old/";
    EXPECT_TRUE(has(*files, "assets/props/crate.bin")) << "and the model's own files";
    EXPECT_TRUE(has(*files, "assets/audio/boots.ogg")) << "a nested prefab's own references";
    EXPECT_TRUE(has(*files, "assets/models/chevron.gltf")) << "a node a variant adds";
    EXPECT_TRUE(has(*files, "assets/audio/vet.ogg")) << "a component a variant adds to a node";
    for (const auto& f : files->files) EXPECT_FALSE(f.path.ends_with(".meta")) << f.path;
    // The prefabs are assets with GUIDs in the index.
    const auto it = std::find_if(files->assets.begin(), files->assets.end(), [](const auto& a) { return a.path == "assets/units/unit.prefab.json"; });
    ASSERT_NE(it, files->assets.end());
    EXPECT_EQ(it->guid, guid_n(10));
    EXPECT_EQ(it->type.kind, engine::asset::AssetKind::prefab);
}

TEST(PrefabPack, AMissingNestedPrefabIsAnErrorNamingThePrefabAndTheNode) {
    Game g1;
    std::filesystem::remove(g1.game.path() / "assets/units/props/rifle.prefab.json");
    std::filesystem::remove(g1.game.path() / "assets/units/props/rifle.prefab.json.meta");
    auto files = g1.collect();
    ASSERT_FALSE(files.has_value());
    EXPECT_NE(files.error().message.find("assets/units/unit.prefab.json"), std::string::npos) << files.error().message;
    EXPECT_NE(files.error().message.find("d4b0be09"), std::string::npos) << files.error().message;
    EXPECT_NE(files.error().message.find("is not in the project"), std::string::npos) << files.error().message;
}

TEST(PrefabPack, AMissingBaseAMalformedPrefabAndAMissingAssetAreErrors) {
    {
        Game g1;
        g1.game.write("assets/units/lost.prefab.json", R"({"format": 1, "base": "guid:)" + g(99) + R"("})");
        auto files = g1.collect();
        ASSERT_FALSE(files.has_value());
        EXPECT_NE(files.error().message.find("lost.prefab.json"), std::string::npos) << files.error().message;
        EXPECT_NE(files.error().message.find("base"), std::string::npos) << files.error().message;
    }
    {
        Game g1;
        g1.game.write("assets/units/broken.prefab.json", "{\"format\": 1, \"nodes\": [");
        auto files = g1.collect();
        ASSERT_FALSE(files.has_value());
        EXPECT_NE(files.error().message.find("broken.prefab.json"), std::string::npos) << files.error().message;
    }
    {
        Game g1;
        g1.game.write("assets/units/ghost.prefab.json", R"({"format": 1, "nodes": [{"id": "a1b2c3d4", "parent": null, "name": "G",
            "components": {"audio_source": {"clip": "assets/audio/never.ogg"}}}]})");
        auto files = g1.collect();
        ASSERT_FALSE(files.has_value());
        EXPECT_NE(files.error().message.find("ghost.prefab.json"), std::string::npos) << files.error().message;
        EXPECT_NE(files.error().message.find("never.ogg"), std::string::npos) << files.error().message;
    }
    {
        Game g1; // a nested prefab that is not a prefab file
        g1.game.write("assets/units/notaprefab.prefab.json", R"({"format": 1, "nodes": [{"id": "a1b2c3d4", "parent": null, "name": "N", "components": {}},
            {"id": "a1b2c3d5", "parent": "a1b2c3d4", "name": "x", "prefab": "assets/props/crate.gltf"}]})");
        auto files = g1.collect();
        ASSERT_FALSE(files.has_value());
        EXPECT_NE(files.error().message.find("not a prefab"), std::string::npos) << files.error().message;
    }
}

} // namespace
