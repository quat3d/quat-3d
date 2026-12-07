// Migrating a project to asset identities (ROADMAP E2.3, docs/design/asset-db.md
// §8) and finding referrers: metas minted, scenes rewritten to format 3,
// idempotent, `--check` (dry run) reports exactly what a run would change.

#include <algorithm>
#include <filesystem>
#include <string>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "asset_db/asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/scene/asset_migrate.hpp"
#include "engine/scene/asset_migrate_api.hpp"
#include "scene/asset_ref_walk.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::scene::migrate_assets;
using engine::scene::MigrateOptions;
using nlohmann::json;
using quat::test::guid_n;
using quat::test::meta_text;

// Every field the codecs read as an asset reference, as bare paths (a version 2 scene).
const char* const k_old_scene = R"({
  "version": 2,
  "environment": {"hdri": "assets/sky/dusk.hdr"},
  "entities": [
    {"name": "Hero", "parent": -1,
     "mesh": {"mesh_key": "assets/meshes/hero.glb#mesh0.prim0", "material_key": "", "gltf": "assets/meshes/hero.glb"},
     "model_node": {"gltf": "assets/meshes/hero.glb", "node": 1}},
    {"name": "Trees", "parent": -1, "instanced_mesh": {"gltf": "./assets/meshes/tree.glb", "instances": []}},
    {"name": "Music", "parent": -1, "audio_source": {"clip": "assets/audio/theme.ogg"}},
    {"name": "Mark", "parent": -1,
     "decal": {"albedo": "assets/decals/a.png", "normal_map": "assets/decals/n.png", "orm": "assets/decals/o.png"}},
    {"name": "Sparks", "parent": -1, "particle_emitter": {"texture": "assets/particles/spark.png"}},
    {"name": "Ground", "parent": -1,
     "terrain": {"material": {"layers": [{"name": "grass", "texture": "assets/terrain/sets/grass"}, {"name": "rock", "texture": "rock"}]}}},
    {"name": "Coin", "parent": -1, "script": {"path": "coin.lua"}},
    {"name": "Absent", "parent": -1, "audio_source": {"clip": "assets/audio/never_existed.ogg"}}
  ]
})";

struct Project {
    quat::test::TempProject p{"quat_migrate"};
    Project() {
        for (const char* file : {"assets/sky/dusk.hdr", "assets/meshes/hero.glb", "assets/meshes/tree.glb", "assets/audio/theme.ogg",
                                 "assets/decals/a.png", "assets/decals/n.png", "assets/decals/o.png", "assets/particles/spark.png",
                                 "assets/scripts/coin.lua"}) {
            p.write(file, "x");
        }
        p.write("assets/terrain/sets/grass/albedo.png", "x");
        p.write("assets/terrain/sets/grass.meta", meta_text(guid_n(500), "folder")); // an asset folder (Q2)
        p.write("assets/audio/theme.ogg.meta", meta_text(guid_n(1), "audio")); // one asset already has its meta
        p.write("assets/shaders/water.slang", "// shader");
        p.write("assets/README.md", "text");
        p.write("assets/scenes/level.json", k_old_scene);
        p.write("assets/data/units.json", R"({"units": [{"name": "footman", "model": "assets/meshes/hero.glb"}]})");
        p.write("assets/scripts/coin.lua", "local hero = \"assets/meshes/hero.glb\"\nreturn {}");
    }
    [[nodiscard]] json scene() const { return json::parse(p.read("assets/scenes/level.json")); }
};

TEST(AssetMigrate, DryRunReportsWhatARunWouldDoAndWritesNothing) {
    Project proj;
    const std::string scene_before = proj.p.read("assets/scenes/level.json");
    auto              report = migrate_assets(proj.p.path());
    ASSERT_OK(report);
    EXPECT_TRUE(report->dry_run);
    EXPECT_TRUE(report->changed());
    EXPECT_FALSE(report->minted.empty());
    EXPECT_NE(std::find(report->minted.begin(), report->minted.end(), "assets/meshes/hero.glb"), report->minted.end());
    EXPECT_EQ(std::find(report->minted.begin(), report->minted.end(), "assets/audio/theme.ogg"), report->minted.end()) << "it has a meta";
    EXPECT_EQ(std::find(report->minted.begin(), report->minted.end(), "assets/shaders/water.slang"), report->minted.end())
        << "shaders and text files are not assets a game loads";
    EXPECT_EQ(std::find(report->minted.begin(), report->minted.end(), "assets/README.md"), report->minted.end());
    ASSERT_EQ(report->scenes.size(), 1U) << "the data file is no scene";
    EXPECT_EQ(report->scenes[0].path, "assets/scenes/level.json");
    EXPECT_EQ(report->scenes[0].version_from, 2);
    EXPECT_EQ(report->scenes[0].references, 11) << "every site with an asset that has (or would get) a GUID";
    // Nothing on disk changed.
    EXPECT_EQ(proj.p.read("assets/scenes/level.json"), scene_before);
    EXPECT_FALSE(proj.p.exists("assets/meshes/hero.glb.meta"));
    EXPECT_FALSE(proj.p.exists(".quat"));
}

TEST(AssetMigrate, RunMintsMetasAndRewritesScenesToFormat3) {
    Project proj;
    MigrateOptions opts;
    opts.dry_run = false;
    auto report = migrate_assets(proj.p.path(), opts);
    ASSERT_OK(report);
    EXPECT_FALSE(report->dry_run);
    EXPECT_TRUE(proj.p.exists("assets/meshes/hero.glb.meta"));
    EXPECT_TRUE(proj.p.exists("assets/decals/a.png.meta"));
    EXPECT_FALSE(proj.p.exists("assets/shaders/water.slang.meta"));
    EXPECT_FALSE(proj.p.exists("assets/README.md.meta"));
    EXPECT_EQ(proj.p.read("assets/audio/theme.ogg.meta"), meta_text(guid_n(1), "audio")) << "an existing meta is never touched";

    const json scene = proj.scene();
    EXPECT_EQ(scene["version"], 3);
    const auto ref = [&](const json& slot, const std::string& path) {
        ASSERT_TRUE(slot.is_object()) << slot.dump();
        EXPECT_EQ(slot["path"], path);
        EXPECT_EQ(slot["guid"].get<std::string>().size(), 32U);
    };
    ref(scene["environment"]["hdri"], "assets/sky/dusk.hdr");
    ref(scene["entities"][0]["mesh"]["gltf"], "assets/meshes/hero.glb");
    ref(scene["entities"][0]["model_node"]["gltf"], "assets/meshes/hero.glb");
    ref(scene["entities"][1]["instanced_mesh"]["gltf"], "assets/meshes/tree.glb");
    ref(scene["entities"][2]["audio_source"]["clip"], "assets/audio/theme.ogg");
    EXPECT_EQ(scene["entities"][2]["audio_source"]["clip"]["guid"], engine::asset_db::guid_to_string(guid_n(1))) << "the existing meta's GUID";
    ref(scene["entities"][3]["decal"]["albedo"], "assets/decals/a.png");
    ref(scene["entities"][3]["decal"]["normal_map"], "assets/decals/n.png");
    ref(scene["entities"][3]["decal"]["orm"], "assets/decals/o.png");
    ref(scene["entities"][4]["particle_emitter"]["texture"], "assets/particles/spark.png");
    ref(scene["entities"][5]["terrain"]["material"]["layers"][0]["texture"], "assets/terrain/sets/grass");
    EXPECT_TRUE(scene["entities"][5]["terrain"]["material"]["layers"][1]["texture"].is_string()) << "a built-in name has no asset";
    ref(scene["entities"][6]["script"]["path"], "coin.lua");
    EXPECT_TRUE(scene["entities"][7]["audio_source"]["clip"].is_string()) << "a missing file stays a path";
    // The mesh keys and everything else are as they were.
    EXPECT_EQ(scene["entities"][0]["mesh"]["mesh_key"], "assets/meshes/hero.glb#mesh0.prim0");
    // Scripts and other data files are untouched.
    EXPECT_EQ(proj.p.read("assets/scripts/coin.lua"), "local hero = \"assets/meshes/hero.glb\"\nreturn {}");
    EXPECT_NE(proj.p.read("assets/data/units.json").find("assets/meshes/hero.glb"), std::string::npos);
}

TEST(AssetMigrate, IsIdempotentAndCheckSeesNothingAfterwards) {
    Project proj;
    MigrateOptions run;
    run.dry_run = false;
    ASSERT_OK(migrate_assets(proj.p.path(), run));
    const std::string scene = proj.p.read("assets/scenes/level.json");
    const std::string meta = proj.p.read("assets/meshes/hero.glb.meta");
    auto again = migrate_assets(proj.p.path(), run);
    ASSERT_OK(again);
    EXPECT_FALSE(again->changed());
    EXPECT_TRUE(again->minted.empty());
    EXPECT_TRUE(again->scenes.empty());
    EXPECT_EQ(proj.p.read("assets/scenes/level.json"), scene) << "not rewritten";
    EXPECT_EQ(proj.p.read("assets/meshes/hero.glb.meta"), meta);
    auto check = migrate_assets(proj.p.path());
    ASSERT_OK(check);
    EXPECT_FALSE(check->changed()) << "--check exits zero on a migrated project";
}

TEST(AssetMigrate, RefreshesAStaleHintAndWarnsAboutAGuidNoAssetHas) {
    Project proj;
    MigrateOptions run;
    run.dry_run = false;
    ASSERT_OK(migrate_assets(proj.p.path(), run));
    // A file moves with its meta: the scene's hint is stale until migrated again.
    fs::create_directories(proj.p.path() / "assets" / "props");
    fs::rename(proj.p.path() / "assets/meshes/hero.glb", proj.p.path() / "assets/props/hero.glb");
    fs::rename(proj.p.path() / "assets/meshes/hero.glb.meta", proj.p.path() / "assets/props/hero.glb.meta");
    auto check = migrate_assets(proj.p.path());
    ASSERT_OK(check);
    EXPECT_TRUE(check->changed()) << "check fails: the hints are out of date";
    ASSERT_EQ(check->scenes.size(), 1U);
    EXPECT_EQ(check->scenes[0].references, 2);
    ASSERT_OK(migrate_assets(proj.p.path(), run));
    EXPECT_EQ(proj.scene()["entities"][0]["mesh"]["gltf"]["path"], "assets/props/hero.glb");
    EXPECT_FALSE(migrate_assets(proj.p.path()).value().changed());
    // A GUID that no asset has is reported and left alone.
    json scene = proj.scene();
    scene["entities"][2]["audio_source"]["clip"] = {{"guid", "0000000000000000a5a5000000000999"}, {"path", "assets/audio/lost.ogg"}};
    proj.p.write("assets/scenes/level.json", scene.dump(2));
    auto lost = migrate_assets(proj.p.path());
    ASSERT_OK(lost);
    EXPECT_FALSE(lost->warnings.empty());
    bool named = false;
    for (const std::string& w : lost->warnings) named = named || w.find("lost.ogg") != std::string::npos;
    EXPECT_TRUE(named) << "the warning names the last path";
    EXPECT_FALSE(lost->changed()) << "left alone, so nothing to do";
}

TEST(AssetMigrate, FindsWhatReferencesAnAsset) {
    Project proj;
    MigrateOptions run;
    run.dry_run = false;
    ASSERT_OK(migrate_assets(proj.p.path(), run));
    fs::create_directories(proj.p.path() / "assets" / "props");
    fs::rename(proj.p.path() / "assets/meshes/hero.glb", proj.p.path() / "assets/props/hero.glb");
    fs::rename(proj.p.path() / "assets/meshes/hero.glb.meta", proj.p.path() / "assets/props/hero.glb.meta");
    engine::asset_db::AssetDatabase db(proj.p.path());
    ASSERT_TRUE(db.scan(quat::test::plain_scan()).has_value());
    auto found = engine::scene::find_asset_referrers(proj.p.path(), db, "assets/props/hero.glb");
    ASSERT_OK(found);
    EXPECT_EQ(found->guid.size(), 32U);
    ASSERT_EQ(found->scenes.size(), 1U) << "found by GUID although the hints name the old path";
    EXPECT_EQ(found->scenes[0].scene, "assets/scenes/level.json");
    ASSERT_EQ(found->scenes[0].sites.size(), 2U);
    EXPECT_EQ(found->scenes[0].sites[0], "entities[0] 'Hero' mesh.gltf");
    EXPECT_EQ(found->scenes[0].sites[1], "entities[0] 'Hero' model_node.gltf");
    // The script names the old path in a literal: it does not name the new one.
    EXPECT_TRUE(found->scripts.empty());
    auto old = engine::scene::find_asset_referrers(proj.p.path(), db, "assets/meshes/hero.glb");
    ASSERT_OK(old);
    EXPECT_EQ(old->scripts, std::vector<std::string>({"assets/scripts/coin.lua"})) << "scripts are found by their literal";
    EXPECT_FALSE(engine::scene::find_asset_referrers(proj.p.path(), db, "../x").has_value());
}

TEST(AssetMigrate, KeepsTheFormattingOfAHandWrittenScene) {
    quat::test::TempProject p("quat_migrate_format");
    p.write("assets/audio/a.ogg", "x");
    p.write("assets/audio/a.ogg.meta", meta_text(guid_n(7), "audio"));
    const std::string before =
        "{\n  \"version\": 2,\n  \"entities\": [\n"
        "    { \"parent\": -1, \"audio_source\": { \"loop\": true, \"clip\": \"assets/audio/a.ogg\" }, \"name\": \"Mu}sic{\" },\n"
        "    {\"name\":\"Tight\",\"audio_source\":{\"clip\":\"assets/audio/a.ogg\"}}\n"
        "  ]\n}\n";
    p.write("assets/scenes/hand.json", before);
    MigrateOptions run;
    run.dry_run = false;
    auto report = migrate_assets(p.path(), run);
    ASSERT_OK(report);
    const std::string g = engine::asset_db::guid_to_string(guid_n(7));
    const std::string expected =
        "{\n  \"version\": 3,\n  \"entities\": [\n"
        "    { \"parent\": -1, \"audio_source\": { \"loop\": true, \"clip\": { \"guid\": \"" + g + "\", \"path\": \"assets/audio/a.ogg\" } }, \"name\": \"Mu}sic{\" },\n"
        "    {\"name\":\"Tight\",\"audio_source\":{\"clip\":{ \"guid\": \"" + g + "\", \"path\": \"assets/audio/a.ogg\" }}}\n"
        "  ]\n}\n";
    EXPECT_EQ(p.read("assets/scenes/hand.json"), expected) << "only the references and the version changed";
    // A scene with no version key gets one.
    p.write("assets/scenes/nover.json", "{\n  \"entities\": []\n}\n");
    p.write("assets/scenes/nover2.json", "{\"entities\": []}");
    ASSERT_OK(migrate_assets(p.path(), run));
    EXPECT_EQ(p.read("assets/scenes/nover.json"), "{\n  \"version\": 3,\n  \"entities\": []\n}\n");
    EXPECT_EQ(p.read("assets/scenes/nover2.json"), "{ \"version\": 3,\"entities\": []}");
    EXPECT_FALSE(migrate_assets(p.path()).value().changed());
}

TEST(AssetRefScan, FindsTheSpansAndLabelsThemWithTheEntityName) {
    const std::string text =
        R"({"version":2,"entities":[{"audio_source":{"clip":"assets/a.ogg"},"name":"Late"},)"
        R"({"name":"B","terrain":{"material":{"layers":[{"texture":"rock"},{"texture":""}]}},"script":{"path":{"guid":"x"}}},)"
        R"({"name":"W","biome":{"recipes":[{"gltf_path":"assets/pine.glb"},{"gltf_path":""}]},"sim_world":{"map":"assets/a.rtsmap"}}],)"
        R"("environment":{"hdri":"assets/sky.hdr"},"other":{"clip":"not/a/ref"}})";
    auto scan = engine::scene::scan_scene_text(text);
    ASSERT_TRUE(scan.has_value()) << scan.error();
    ASSERT_EQ(scan->refs.size(), 6U) << "the empty texture and the unrelated key are no slots";
    EXPECT_EQ(scan->refs[0].where, "entities[0] 'Late' audio_source.clip");
    EXPECT_EQ(text.substr(scan->refs[0].begin, scan->refs[0].end - scan->refs[0].begin), "\"assets/a.ogg\"");
    EXPECT_EQ(scan->refs[1].where, "entities[1] 'B' terrain.material.layers[0].texture");
    EXPECT_EQ(scan->refs[2].where, "entities[1] 'B' script.path");
    EXPECT_EQ(scan->refs[2].prefix, "assets/scripts/");
    EXPECT_EQ(text.substr(scan->refs[2].begin, scan->refs[2].end - scan->refs[2].begin), "{\"guid\":\"x\"}");
    EXPECT_EQ(scan->refs[3].where, "entities[2] 'W' biome.recipes[0].gltf_path");
    EXPECT_EQ(scan->refs[4].where, "entities[2] 'W' sim_world.map");
    EXPECT_EQ(scan->refs[5].where, "environment.hdri");
    ASSERT_TRUE(scan->version.has_value());
    EXPECT_EQ(text.substr(scan->version->first, scan->version->second - scan->version->first), "2");
    // The walker over a parsed document sees the same sites.
    auto doc = nlohmann::ordered_json::parse(text);
    std::vector<std::string> where;
    engine::scene::for_each_asset_ref(doc, [&](engine::scene::AssetRefSite& site) { where.push_back(site.where); });
    ASSERT_EQ(where.size(), 6U);
    for (std::size_t i = 0; i < 6; ++i) EXPECT_EQ(where[i], scan->refs[i].where) << i;
}

TEST(AssetRefScan, RefusesWhatIsNoSceneAndWhatItCannotRead) {
    for (const char* bad : {"", "[]", "{", "{\"entities\": {}}", "{\"entities\": [ }", "{\"a\": tru e", "{\"entities\":[]} x",
                            "{\"entities\":[],}", "{\"entities\":[\"unterminated]}", "\"entities\"", "{\"units\": []}"}) {
        EXPECT_FALSE(engine::scene::scan_scene_text(bad).has_value()) << bad;
    }
    std::string deep = R"({"entities":[],"x":)" + std::string(200, '[') + std::string(200, ']') + "}";
    EXPECT_FALSE(engine::scene::scan_scene_text(deep).has_value()) << "nested too deeply for a scene";
    // An `entities` that is an object, with a non-numeric index, never yields a site.
    auto odd = engine::scene::scan_scene_text(R"({"entities":[],"entities":{"a":{"audio_source":{"clip":"x"}}}})");
    if (odd) {
        EXPECT_TRUE(odd->refs.empty());
    }
}

TEST(AssetMigrate, TheJsonSurface) {
    Project proj;
    auto dry = engine::scene::asset_migrate_call(proj.p.path(), json::object());
    ASSERT_TRUE(dry.has_value()) << dry.error().message;
    EXPECT_EQ((*dry)["dry_run"], true);
    EXPECT_EQ((*dry)["changed"], true);
    EXPECT_GT((*dry)["minted_total"].get<int>(), 5);
    EXPECT_FALSE(engine::scene::asset_migrate_call(proj.p.path(), json{{"dry_run", "yes"}}).has_value());
    EXPECT_FALSE(engine::scene::asset_migrate_call(proj.p.path(), json{{"colour", 1}}).has_value());
    auto run = engine::scene::asset_migrate_call(proj.p.path(), json{{"dry_run", false}});
    ASSERT_TRUE(run.has_value()) << run.error().message;
    EXPECT_EQ((*run)["scenes_total"], 1);
    auto refs = engine::scene::asset_references_call(proj.p.path(), json{{"path", "assets/audio/theme.ogg"}});
    ASSERT_TRUE(refs.has_value()) << refs.error().message;
    EXPECT_EQ((*refs)["guid"], engine::asset_db::guid_to_string(guid_n(1)));
    ASSERT_EQ((*refs)["scenes"].size(), 1U);
    auto by_guid = engine::scene::asset_references_call(proj.p.path(), json{{"guid", engine::asset_db::guid_to_string(guid_n(1))}});
    ASSERT_TRUE(by_guid.has_value()) << by_guid.error().message;
    EXPECT_EQ((*by_guid)["path"], "assets/audio/theme.ogg");
    EXPECT_FALSE(engine::scene::asset_references_call(proj.p.path(), json::object()).has_value());
    auto unknown = engine::scene::asset_references_call(proj.p.path(), json{{"guid", "0000000000000000a5a50000000009ff"}});
    ASSERT_FALSE(unknown.has_value());
    EXPECT_EQ(unknown.error().kind, engine::asset_db::ApiError::Kind::not_found);
}

} // namespace
