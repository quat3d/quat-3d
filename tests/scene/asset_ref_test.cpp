// Asset references in scene data (ROADMAP E2.3, docs/design/asset-db.md D4 and
// §4.2): a component field that names an asset reads a path, "guid:<hex>" or
// {guid, path}; the GUID wins, a stale path hint is followed and warned about
// once, a missing asset keeps its hint, and saving writes {guid, path} with the
// current path. No GPU: the codec, the entity reader and the reference scanner.

#include <cctype>
#include <filesystem>
#include <memory>
#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "asset_db/asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/scene/asset_refs.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene_references.hpp"
#include "scene/scene_io_refs.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::asset_db::AssetDatabase;
using engine::asset_db::guid_to_string;
using engine::scene::AssetRefEvent;
using engine::scene::AssetRefReport;
using engine::scene::ScopedAssetRefs;
using nlohmann::json;
using quat::test::guid_n;
using quat::test::meta_text;
using quat::test::plain_scan;

// A project with a managed clip, model and script, and a file without a meta.
struct Project {
    quat::test::TempProject        p{"quat_assetref"};
    std::shared_ptr<AssetDatabase> db;
    Project() {
        p.write("assets/audio/theme.ogg", "ogg");
        p.write("assets/audio/theme.ogg.meta", meta_text(guid_n(1), "audio"));
        p.write("assets/meshes/hero.glb", "glb");
        p.write("assets/meshes/hero.glb.meta", meta_text(guid_n(2), "model"));
        p.write("assets/scripts/coin.lua", "return {}");
        p.write("assets/scripts/coin.lua.meta", meta_text(guid_n(3), "script"));
        p.write("assets/audio/bare.ogg", "ogg");
        db = std::make_shared<AssetDatabase>(p.path());
        rescan();
    }
    void rescan() { ASSERT_TRUE(db->scan(plain_scan()).has_value()); }
    void move(const std::string& from, const std::string& to) {
        fs::create_directories((p.path() / to).parent_path());
        fs::rename(p.path() / from, p.path() / to);
        fs::rename(p.path() / (from + ".meta"), p.path() / (to + ".meta"));
        rescan();
    }
};

[[nodiscard]] std::string g(std::uint64_t n) { return guid_to_string(guid_n(n)); }

// Applies `component` to a fresh entity under a reading scope; returns the audio clip.
struct Read {
    entt::registry registry;
    entt::entity   entity = registry.create();
    AssetRefReport report;
};

TEST(AssetRef, ABarePathIsItselfWithOrWithoutADatabase) {
    Project   proj;
    Read      r;
    ScopedAssetRefs scope({proj.db, &r.report, false});
    ASSERT_OK(engine::scene::apply_component(r.registry, r.entity, "audio_source", {{"clip", "assets/audio/theme.ogg"}}, false));
    EXPECT_EQ(r.registry.get<engine::scene::AudioSource>(r.entity).clip, "assets/audio/theme.ogg");
    EXPECT_TRUE(r.report.events.empty()) << "a path that names an asset is not news";
    // Nothing attached: the same.
    Read bare;
    ASSERT_OK(engine::scene::apply_component(bare.registry, bare.entity, "audio_source", {{"clip", "x.ogg"}}, false));
    EXPECT_EQ(bare.registry.get<engine::scene::AudioSource>(bare.entity).clip, "x.ogg");
}

TEST(AssetRef, ANestedScopeWithoutADatabaseInheritsTheEnclosingOne) {
    Project proj;
    proj.move("assets/audio/theme.ogg", "assets/music/theme.ogg");
    ScopedAssetRefs outer({proj.db, nullptr, false});
    Read r;
    {
        ScopedAssetRefs inner(&r.report, false); // as scene_references and load_scene open one
        ASSERT_OK(engine::scene::apply_component(r.registry, r.entity, "audio_source",
                                                 {{"clip", {{"guid", g(1)}, {"path", "assets/audio/theme.ogg"}}}}, false));
    }
    EXPECT_EQ(r.registry.get<engine::scene::AudioSource>(r.entity).clip, "assets/music/theme.ogg");
    EXPECT_EQ(r.report.warnings().size(), 1U);
}

TEST(AssetRef, TheGuidWinsAndAStaleHintIsFollowedAndWarnedOnce) {
    Project proj;
    proj.move("assets/audio/theme.ogg", "assets/music/theme.ogg");
    Read r;
    ScopedAssetRefs scope({proj.db, &r.report, false});
    const json ref = {{"guid", g(1)}, {"path", "assets/audio/theme.ogg"}}; // as the scene was saved
    scope.set_owner("entities[0] 'Music'");
    ASSERT_OK(engine::scene::apply_component(r.registry, r.entity, "audio_source", {{"clip", ref}}, false));
    EXPECT_EQ(r.registry.get<engine::scene::AudioSource>(r.entity).clip, "assets/music/theme.ogg");
    // A second entity with the same stale reference: still one warning.
    const entt::entity again = r.registry.create();
    scope.set_owner("entities[1] 'Menu'");
    ASSERT_OK(engine::scene::apply_component(r.registry, again, "audio_source", {{"clip", ref}}, false));
    const auto warnings = r.report.warnings();
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_NE(warnings[0].find("entities[0] 'Music' audio_source.clip"), std::string::npos) << warnings[0];
    EXPECT_NE(warnings[0].find("stale"), std::string::npos);
    EXPECT_NE(warnings[0].find("assets/music/theme.ogg"), std::string::npos);
    EXPECT_NE(warnings[0].find(g(1)), std::string::npos);
    EXPECT_EQ(r.registry.get<engine::scene::AudioSource>(again).clip, "assets/music/theme.ogg");
}

TEST(AssetRef, TheGuidStringFormAndAnUnknownGuidWithAGoodHint) {
    Project proj;
    Read    r;
    ScopedAssetRefs scope({proj.db, &r.report, false});
    ASSERT_OK(engine::scene::apply_component(r.registry, r.entity, "audio_source", {{"clip", "guid:" + g(1)}}, false));
    EXPECT_EQ(r.registry.get<engine::scene::AudioSource>(r.entity).clip, "assets/audio/theme.ogg");
    // The GUID is not known but the hint names an asset: its GUID is adopted, stale.
    const entt::entity other = r.registry.create();
    ASSERT_OK(engine::scene::apply_component(r.registry, other, "audio_source",
                                             {{"clip", {{"guid", g(99)}, {"path", "assets/audio/theme.ogg"}}}}, false));
    EXPECT_EQ(r.registry.get<engine::scene::AudioSource>(other).clip, "assets/audio/theme.ogg");
    ASSERT_EQ(r.report.events.size(), 1U);
    EXPECT_EQ(r.report.events[0].state, AssetRefEvent::State::stale_hint);
    EXPECT_EQ(r.report.events[0].guid, g(1)) << "the file's GUID";
}

TEST(AssetRef, AMissingAssetKeepsItsHintAndNamesTheOwner) {
    Project proj;
    Read    r;
    ScopedAssetRefs scope({proj.db, &r.report, false});
    scope.set_owner("entities[4] 'Gone'");
    ASSERT_OK(engine::scene::apply_component(r.registry, r.entity, "audio_source",
                                             {{"clip", {{"guid", g(77)}, {"path", "assets/audio/gone.ogg"}}}}, false));
    EXPECT_EQ(r.registry.get<engine::scene::AudioSource>(r.entity).clip, "assets/audio/gone.ogg")
        << "the loader finds no file and uses the default asset, as it always did";
    const auto warnings = r.report.warnings();
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_NE(warnings[0].find("entities[4] 'Gone' audio_source.clip"), std::string::npos) << warnings[0];
    EXPECT_NE(warnings[0].find(g(77)), std::string::npos);
    EXPECT_NE(warnings[0].find("assets/audio/gone.ogg"), std::string::npos);
    EXPECT_NE(warnings[0].find("default asset"), std::string::npos);
    // A path-only reference to a missing file stays the loader's to report.
    Read plain;
    ScopedAssetRefs scope2({proj.db, &plain.report, false});
    ASSERT_OK(engine::scene::apply_component(plain.registry, plain.entity, "audio_source", {{"clip", "assets/audio/none.ogg"}}, false));
    EXPECT_TRUE(plain.report.warnings().empty());
}

TEST(AssetRef, MalformedReferencesAreErrorsThatNameTheField) {
    Project proj;
    Read    r;
    ScopedAssetRefs scope({proj.db, &r.report, false});
    for (const json& bad : {json::object(), json{{"guid", "zz"}}, json{{"path", 3}}, json{{"guid", g(1)}, {"colour", 1}},
                            json(5), json("guid:short"), json::array()}) {
        auto ok = engine::scene::apply_component(r.registry, r.entity, "audio_source", {{"clip", bad}}, false);
        ASSERT_FALSE(ok.has_value()) << bad.dump();
        EXPECT_NE(ok.error().message.find("clip"), std::string::npos) << ok.error().message;
    }
    EXPECT_FALSE(r.registry.all_of<engine::scene::AudioSource>(r.entity)) << "a bad value changes nothing";
}

TEST(AssetRef, SavingWritesGuidAndTheCurrentPathOnlyWhenAsked) {
    Project proj;
    entt::registry registry;
    const entt::entity e = registry.create();
    registry.emplace<engine::scene::AudioSource>(e).clip = "assets/audio/theme.ogg";
    const entt::entity bare = registry.create();
    registry.emplace<engine::scene::AudioSource>(bare).clip = "assets/audio/bare.ogg";
    {
        ScopedAssetRefs reading({proj.db, nullptr, false}); // a database, but not saving
        EXPECT_EQ(engine::scene::encode_components(registry, e, {})["audio_source"]["clip"], "assets/audio/theme.ogg")
            << "remote clients keep seeing paths";
    }
    ScopedAssetRefs writing({proj.db, nullptr, true});
    const json clip = engine::scene::encode_components(registry, e, {})["audio_source"]["clip"];
    EXPECT_EQ(clip, (json{{"guid", g(1)}, {"path", "assets/audio/theme.ogg"}}));
    EXPECT_EQ(engine::scene::encode_components(registry, bare, {})["audio_source"]["clip"], "assets/audio/bare.ogg")
        << "no .meta, no guid: a path";
    // Written and read back after a move: the hint is rewritten to the current path.
    proj.move("assets/audio/theme.ogg", "assets/music/theme.ogg");
    Read r;
    {
        ScopedAssetRefs reading({proj.db, &r.report, false}); // the innermost scope decides: reading, not writing
        ASSERT_OK(engine::scene::apply_component(r.registry, r.entity, "audio_source", {{"clip", clip}}, false));
    }
    registry.get<engine::scene::AudioSource>(e).clip = r.registry.get<engine::scene::AudioSource>(r.entity).clip;
    EXPECT_EQ(engine::scene::encode_components(registry, e, {})["audio_source"]["clip"],
              (json{{"guid", g(1)}, {"path", "assets/music/theme.ogg"}}));
}

// Every component field the codec reads as an asset reference: a GUID reference
// with a stale hint resolves to the file's current path, and saving writes
// {guid, path} again. A field added to the codec belongs in this table (and in
// src/scene/asset_ref_walk.cpp, which the migration uses).
struct FieldCase {
    const char*              component;
    std::vector<std::string> path;     // where the reference sits in the component's JSON
    std::string              asset;    // the managed asset it names (project-relative)
    std::string              prefix;   // folder the field is relative to ("" or "assets/scripts/")
    int                      guid = 0; // guid_n
};

TEST(AssetRef, EveryCodecFieldThatNamesAnAssetResolvesAndSavesAReference) {
    quat::test::TempProject p("quat_assetref_fields");
    const std::vector<FieldCase> cases = {
        {"instanced_mesh", {"gltf"}, "assets/meshes/tree.glb", "", 11},
        {"audio_source", {"clip"}, "assets/audio/a.ogg", "", 12},
        {"decal", {"albedo"}, "assets/decals/a.png", "", 13},
        {"decal", {"normal_map"}, "assets/decals/n.png", "", 14},
        {"decal", {"orm"}, "assets/decals/o.png", "", 15},
        {"particle_emitter", {"texture"}, "assets/particles/p.png", "", 16},
        {"script", {"path"}, "assets/scripts/s.lua", "assets/scripts/", 17},
        {"biome", {"recipes", "0", "gltf_path"}, "assets/biomes/pine.glb", "", 18},
        {"sim_world", {"map"}, "assets/maps/arena.rtsmap", "", 19},
    };
    // A numeric key indexes an array (biome recipes), any other names a member.
    const auto step = [](json& at, const std::string& key) -> json& {
        return std::isdigit(static_cast<unsigned char>(key[0])) != 0 ? at[static_cast<std::size_t>(std::stoul(key))] : at[key];
    };
    for (const FieldCase& c : cases) {
        p.write(c.asset, "x");
        const std::string kind = c.asset.ends_with(".glb") ? "model" : c.asset.ends_with(".ogg") ? "audio" : c.asset.ends_with(".lua") ? "script" : c.asset.ends_with(".rtsmap") ? "map" : "texture";
        p.write(c.asset + ".meta", meta_text(guid_n(static_cast<std::uint64_t>(c.guid)), kind));
    }
    auto db = std::make_shared<AssetDatabase>(p.path());
    ASSERT_TRUE(db->scan(plain_scan()).has_value());
    for (const FieldCase& c : cases) {
        const std::string current = c.prefix.empty() ? c.asset : c.asset.substr(c.prefix.size());
        const std::string stale = "old/" + current.substr(current.find_last_of('/') + 1);
        json component = json::object();
        json* slot = &component;
        for (const std::string& key : c.path) slot = &step(*slot, key);
        *slot = {{"guid", g(static_cast<std::uint64_t>(c.guid))}, {"path", stale}};
        const std::string who = std::string(c.component) + "." + c.path.back();

        entt::registry registry;
        const entt::entity e = registry.create();
        {
            AssetRefReport report;
            ScopedAssetRefs reading({db, &report, false});
            auto ok = engine::scene::apply_component(registry, e, c.component, component, false);
            ASSERT_TRUE(ok.has_value()) << who << ": " << ok.error().message;
            EXPECT_EQ(report.warnings().size(), 1U) << who << " reports its stale hint";
        }
        const auto field_of = [&](const json& encoded) {
            const json* at = &encoded[c.component];
            for (const std::string& key : c.path) at = std::isdigit(static_cast<unsigned char>(key[0])) != 0 ? &at->at(static_cast<std::size_t>(std::stoul(key))) : &at->at(key);
            return *at;
        };
        EXPECT_EQ(field_of(engine::scene::encode_components(registry, e, {})), current) << who << " holds the current path";
        ScopedAssetRefs writing({db, nullptr, true});
        EXPECT_EQ(field_of(engine::scene::encode_components(registry, e, {})),
                  (json{{"guid", g(static_cast<std::uint64_t>(c.guid))}, {"path", current}}))
            << who << " is saved as a reference";
    }
}

TEST(AssetRef, AScriptPathIsRelativeToTheScriptsFolderButItsGuidIsTheFiles) {
    Project proj;
    entt::registry registry;
    const entt::entity e = registry.create();
    {
        ScopedAssetRefs scope({proj.db, nullptr, false});
        ASSERT_OK(engine::scene::apply_component(registry, e, "script", {{"path", {{"guid", g(3)}, {"path", "old/coin.lua"}}}}, false));
    }
    EXPECT_EQ(registry.get<engine::scene::Script>(e).path, "coin.lua");
    ScopedAssetRefs writing({proj.db, nullptr, true});
    EXPECT_EQ(engine::scene::encode_components(registry, e, {})["script"]["path"], (json{{"guid", g(3)}, {"path", "coin.lua"}}));
}

TEST(AssetRef, EnvironmentAndMeshReferencesInTheEntityReaderFollowMovedFiles) {
    Project proj;
    proj.move("assets/meshes/hero.glb", "assets/props/hero.glb");
    AssetRefReport report;
    ScopedAssetRefs scope({proj.db, &report, false});
    const json doc = json::parse(R"({"version": 3, "entities": [
        {"name": "Hero", "parent": -1,
         "mesh": {"mesh_key": "assets/meshes/hero.glb#mesh0.prim0", "material_key": "assets/meshes/hero.glb#mat0",
                  "gltf": {"guid": ")" + g(2) + R"(", "path": "assets/meshes/hero.glb"}, "node": 1}},
        {"name": "Rig", "parent": -1,
         "model_node": {"gltf": ")" + std::string("guid:") + g(2) + R"(", "node": 2}},
        {"name": "Plain", "parent": -1, "mesh": {"mesh_key": "scene_io_test/tri", "material_key": ""}}]})");
    auto entities = engine::scene::scene_io_detail::read_entities(doc);
    ASSERT_OK(entities);
    ASSERT_EQ(entities->size(), 3U);
    const auto& hero = *(*entities)[0].mesh;
    EXPECT_EQ(hero.gltf, "assets/props/hero.glb");
    EXPECT_EQ(hero.mesh_key, "assets/props/hero.glb#mesh0.prim0") << "keys follow the file, so the cache finds them";
    EXPECT_EQ(hero.material_key, "assets/props/hero.glb#mat0");
    EXPECT_EQ(hero.node, 1);
    EXPECT_EQ((*entities)[1].model->gltf, "assets/props/hero.glb");
    EXPECT_EQ((*entities)[2].mesh->mesh_key, "scene_io_test/tri") << "a code-made mesh has no file";
    const auto warnings = report.warnings();
    ASSERT_EQ(warnings.size(), 1U) << "one stale hint, named once";
    EXPECT_NE(warnings[0].find("entities[0]"), std::string::npos) << warnings[0];
}

TEST(AssetRef, OldSceneVersionsStillRead) {
    for (const int version : {1, 2, 3}) {
        const json doc = {{"version", version},
                          {"entities", json::array({json{{"name", "A"}, {"parent", -1},
                                                         {"mesh", {{"mesh_key", "m#mesh0"}, {"material_key", ""}, {"gltf", "assets/a.glb"}}}}})}};
        auto entities = engine::scene::scene_io_detail::read_entities(doc);
        ASSERT_OK(entities) << version;
        EXPECT_EQ((*entities)[0].mesh->gltf, "assets/a.glb");
    }
    EXPECT_EQ(engine::scene::scene_io_detail::k_scene_version, 3);
}

TEST(AssetRef, TheReferenceScannerReportsGuidPathAndState) {
    Project proj;
    proj.move("assets/audio/theme.ogg", "assets/music/theme.ogg");
    engine::scene::set_default_asset_database(proj.db);
    struct Reset { ~Reset() { engine::scene::set_default_asset_database(nullptr); } } reset;
    const json doc = json::parse(R"({"version": 3, "entities": [
        {"name": "Music", "parent": -1,
         "audio_source": {"clip": {"guid": ")" + g(1) + R"(", "path": "assets/audio/theme.ogg"}}},
        {"name": "Hero", "parent": -1,
         "instanced_mesh": {"gltf": {"guid": ")" + g(2) + R"(", "path": "assets/meshes/hero.glb"}, "instances": []}},
        {"name": "Coin", "parent": -1, "script": {"path": {"guid": ")" + g(3) + R"(", "path": "coin.lua"}}},
        {"name": "Gone", "parent": -1, "audio_source": {"clip": {"guid": ")" + g(88) + R"(", "path": "assets/audio/gone.ogg"}}},
        {"name": "Bare", "parent": -1, "audio_source": {"clip": "assets/audio/bare.ogg"}}]})");
    auto refs = engine::scene::scene_references(doc);
    ASSERT_OK(refs);
    ASSERT_EQ(refs->size(), 5U);
    EXPECT_EQ((*refs)[0].path, "assets/music/theme.ogg");
    EXPECT_EQ((*refs)[0].guid, g(1));
    EXPECT_EQ((*refs)[0].state, "stale_hint");
    EXPECT_EQ((*refs)[1].path, "assets/meshes/hero.glb");
    EXPECT_EQ((*refs)[1].state, "ok");
    EXPECT_EQ((*refs)[2].path, "coin.lua");
    EXPECT_EQ((*refs)[2].guid, g(3));
    EXPECT_EQ((*refs)[3].state, "missing");
    EXPECT_EQ((*refs)[3].guid, g(88));
    EXPECT_EQ((*refs)[4].guid, "") << "no .meta, no guid";
    EXPECT_EQ((*refs)[4].state, "ok");
}

} // namespace
