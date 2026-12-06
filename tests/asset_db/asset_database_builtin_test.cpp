// Built-in assets (ROADMAP E2.2, docs/design/asset-db.md D5 and the owner's Q4):
// the engine's data root carries committed metas with fixed GUIDs and joins the
// project's index read-only; a project asset shadows a built-in at its path, and a
// GUID used on both sides is an error naming both files.

#include <algorithm>
#include <filesystem>
#include <string>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using namespace engine::asset_db;
using quat::test::guid_n;
using quat::test::meta_text;
using quat::test::plain_scan;
using quat::test::TempProject;

[[nodiscard]] bool has_error(const Index& index, std::string_view needle) {
    return std::any_of(index.diagnostics().begin(), index.diagnostics().end(), [&](const Diagnostic& d) {
        return d.severity == Diagnostic::Severity::error && d.message.find(needle) != std::string::npos;
    });
}

struct Roots {
    TempProject project{"quat_adb_proj"};
    TempProject engine{"quat_adb_engine"};
    Roots() {
        engine.write("assets/decals/dirt.png", "png");
        engine.write("assets/decals/dirt.png.meta", meta_text(guid_n(100), "texture"));
        engine.write("assets/meshes/cube.glb", "glb");
        engine.write("assets/meshes/cube.glb.meta", meta_text(guid_n(101), "model"));
        project.write("assets/units/footman.json", "{}");
        project.write("assets/units/footman.json.meta", meta_text(guid_n(1), "data"));
    }
    [[nodiscard]] ScanOptions options() const {
        ScanOptions o = plain_scan();
        o.builtin_root = engine.path();
        return o;
    }
};

TEST(AssetDatabaseBuiltin, BuiltInsJoinTheIndexByPathAndGuid) {
    Roots         r;
    AssetDatabase db(r.project.path());
    ASSERT_OK(db.scan(r.options()));
    const auto index = db.snapshot();
    EXPECT_EQ(index->size(), 3U);
    const IndexEntry* dirt = index->find_path("assets/decals/dirt.png");
    ASSERT_NE(dirt, nullptr);
    EXPECT_TRUE(dirt->builtin);
    EXPECT_EQ(dirt->guid, guid_n(100));
    EXPECT_EQ(db.path_of(guid_n(101)), "assets/meshes/cube.glb");
    EXPECT_FALSE(index->find_path("assets/units/footman.json")->builtin);
    EXPECT_EQ(index->builtin_root(), r.engine.path());
    // The meta of a built-in is read from the engine root.
    auto meta = db.read_meta(*dirt);
    ASSERT_OK(meta);
    EXPECT_EQ(meta->guid, guid_n(100));
    EXPECT_EQ(index->errors(), 0U);
}

TEST(AssetDatabaseBuiltin, TheEngineRootIsNeverWrittenOrCached) {
    Roots r;
    r.engine.write("assets/decals/loose.png", "png"); // a built-in without a meta
    AssetDatabase db(r.project.path());
    auto          opts = r.options();
    opts.mint_missing = true;
    ASSERT_OK(db.scan(opts));
    EXPECT_FALSE(r.engine.exists("assets/decals/loose.png.meta")) << "no mint in the engine root";
    EXPECT_FALSE(r.engine.exists(".quat"));
    EXPECT_EQ(db.guid_of("assets/decals/loose.png"), std::nullopt) << "no meta, no identity: callers use the path";
}

TEST(AssetDatabaseBuiltin, AProjectAssetShadowsABuiltInAtTheSamePath) {
    Roots r;
    r.project.write("assets/decals/dirt.png", "my own dirt");
    r.project.write("assets/decals/dirt.png.meta", meta_text(guid_n(2), "texture"));
    AssetDatabase db(r.project.path());
    ASSERT_OK(db.scan(r.options()));
    const auto index = db.snapshot();
    EXPECT_EQ(db.guid_of("assets/decals/dirt.png"), guid_n(2)) << "the project's wins the path";
    EXPECT_FALSE(index->find_path("assets/decals/dirt.png")->builtin);
    EXPECT_EQ(db.path_of(guid_n(100)), "assets/decals/dirt.png") << "the built-in stays reachable by GUID";
    EXPECT_TRUE(index->find_guid(guid_n(100))->builtin);
    EXPECT_EQ(index->errors(), 0U);
}

TEST(AssetDatabaseBuiltin, AProjectFileWithoutAMetaStillShadowsTheBuiltIn) {
    Roots r;
    r.project.write("assets/decals/dirt.png", "my own dirt"); // no meta
    AssetDatabase db(r.project.path());
    ASSERT_OK(db.scan(r.options()));
    EXPECT_EQ(db.guid_of("assets/decals/dirt.png"), std::nullopt) << "the project's file has no identity; never the built-in's";
    const Resolution res = db.resolve({std::nullopt, "assets/decals/dirt.png"});
    EXPECT_EQ(res.state, Resolution::State::ok);
    EXPECT_FALSE(res.managed);
}

TEST(AssetDatabaseBuiltin, AGuidUsedByBothRootsIsAnErrorNamingBothFiles) {
    Roots r;
    // The project copied a built-in together with its meta.
    r.project.write("assets/mine/dirt_copy.png", "png");
    r.project.write("assets/mine/dirt_copy.png.meta", meta_text(guid_n(100), "texture"));
    AssetDatabase db(r.project.path());
    ASSERT_OK(db.scan(r.options()));
    const auto index = db.snapshot();
    ASSERT_TRUE(has_error(*index, "assets/mine/dirt_copy.png"));
    ASSERT_TRUE(has_error(*index, "assets/decals/dirt.png"));
    EXPECT_EQ(db.path_of(guid_n(100)), "assets/mine/dirt_copy.png") << "the project's file keeps the GUID";
    EXPECT_EQ(index->find_path("assets/decals/dirt.png"), nullptr) << "the built-in is left out";
}

TEST(AssetDatabaseBuiltin, ABrokenBuiltInMetaIsAnErrorAndTheRestStillLoads) {
    Roots r;
    r.engine.write("assets/decals/bad.png", "png");
    r.engine.write("assets/decals/bad.png.meta", "{\"format\":1,\"guid\":\"nope\",\"kind\":\"texture\"}");
    AssetDatabase db(r.project.path());
    ASSERT_OK(db.scan(r.options()));
    EXPECT_TRUE(has_error(*db.snapshot(), "guid"));
    EXPECT_EQ(db.snapshot()->size(), 3U);
}

TEST(AssetDatabaseBuiltin, TheSameFolderAsProjectAndEngineIsScannedOnce) {
    Roots r;
    AssetDatabase db(r.project.path());
    auto          opts = plain_scan();
    opts.builtin_root = r.project.path(); // a development build: the repository is both
    ASSERT_OK(db.scan(opts));
    EXPECT_EQ(db.snapshot()->size(), 1U);
    EXPECT_EQ(db.snapshot()->errors(), 0U);
    EXPECT_TRUE(db.snapshot()->builtin_root().empty());
}

TEST(AssetDatabaseBuiltin, ReadOnlyRescansKeepTheBuiltInRoot) {
    Roots r;
    AssetDatabase db(r.project.path());
    ASSERT_OK(db.scan(r.options()));
    r.project.write("assets/units/archer.json", "{}");
    r.project.write("assets/units/archer.json.meta", meta_text(guid_n(3), "data"));
    ASSERT_OK(db.rescan());
    EXPECT_EQ(db.snapshot()->size(), 4U);
    EXPECT_TRUE(db.guid_of("assets/decals/dirt.png").has_value());
    // asset.info on a built-in reports its meta.
    auto info = asset_info(db, nlohmann::json{{"path", "assets/decals/dirt.png"}});
    ASSERT_TRUE(info.has_value()) << info.error().message;
    EXPECT_EQ((*info)["guid"], guid_to_string(guid_n(100)));
}

// The committed metas of the repository's own `assets/` (Q4): every asset the
// AssetManager can load has one, they parse, and no GUID repeats. A new asset
// needs `scripts/gen-builtin-asset-metas.py`; an existing meta is never edited.
TEST(AssetDatabaseBuiltin, EveryEngineAssetHasACommittedMeta) {
    const fs::path root = QUAT_PROJECT_ROOT;
    AssetDatabase  db(root);
    ScanOptions    opts;
    opts.roots = {"assets"};
    opts.use_cache = false;
    opts.write_cache = false;
    ASSERT_OK(db.scan(opts));
    const auto index = db.snapshot();
    for (const Diagnostic& d : index->diagnostics()) {
        ADD_FAILURE() << d.path << ": " << d.message;
    }
    std::vector<std::string> missing;
    for (const std::string& path : index->unmanaged()) {
        const auto kind = engine::asset::asset_kind_from_extension(path);
        // Shaders are compiled by the build and text files are documentation.
        if (kind == engine::asset::AssetKind::shader || kind == engine::asset::AssetKind::text) continue;
        missing.push_back(path);
    }
    EXPECT_TRUE(missing.empty()) << "assets without a .meta (run scripts/gen-builtin-asset-metas.py): "
                                 << ::testing::PrintToString(missing);
    EXPECT_GT(index->size(), 50U);
}

} // namespace
