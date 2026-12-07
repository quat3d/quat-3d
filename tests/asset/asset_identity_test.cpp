// AssetManager identity (ROADMAP E2.2, docs/design/asset-db.md D5): with an asset
// database attached an asset's id is the hash of its GUID (plus the `#sub` key of
// a glTF's parts), so a move or rename keeps it; paths outside the database keep
// the path hash; invalidation and refresh work by GUID; a changed file updates
// the index before the cache is dropped.

#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include <gtest/gtest.h>

#include "asset_db/asset_db_support.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::asset::AssetId;
using engine::asset::AssetManager;
using engine::asset::asset_id_from_guid;
using engine::asset::asset_id_from_path;
using engine::asset_db::AssetDatabase;
using engine::asset_db::Guid;
using quat::test::guid_n;
using quat::test::meta_text;
using quat::test::plain_scan;

struct Thing {
    int value = 0;
};

[[nodiscard]] auto make(int v) {
    return [v](const fs::path&) -> std::expected<Thing, engine::core::Error> { return Thing{v}; };
}

// A project with one managed model, one file without a meta, and a database
// attached to a manager.
struct Fixture {
    quat::test::TempProject        p{"quat_identity"};
    std::shared_ptr<AssetDatabase> db;
    AssetManager                   manager;
    Fixture() {
        p.write("assets/hero.glb", "glb");
        p.write("assets/hero.glb.meta", meta_text(guid_n(1), "model"));
        p.write("assets/bare.png", "png");
        db = std::make_shared<AssetDatabase>(p.path());
        EXPECT_TRUE(db->scan(plain_scan()).has_value());
        manager.attach_database(db);
    }
};

TEST(AssetIdentity, GuidIdsAreStableAndKeepSubKeysApart) {
    const AssetId a = asset_id_from_guid(guid_n(1));
    EXPECT_EQ(a, asset_id_from_guid(guid_n(1)));
    EXPECT_NE(a, asset_id_from_guid(guid_n(2)));
    EXPECT_NE(a, asset_id_from_guid(guid_n(1), "#mesh0"));
    EXPECT_NE(asset_id_from_guid(guid_n(1), "#mesh0"), asset_id_from_guid(guid_n(1), "#mesh1"));
    EXPECT_NE(a, asset_id_from_path("assets/hero.glb")) << "identity and path hashes are separate";
    // Golden: ids key cooked outputs and caches; they must not change by accident.
    EXPECT_EQ(asset_id_from_guid(Guid{0x0123456789abcdefULL, 0xfedcba9876543210ULL}).value, 0xB5CB2CB49784ABFFULL);
}

TEST(AssetIdentity, ManagedPathsUseTheGuidAndOthersKeepThePathHash) {
    Fixture f;
    const auto hero = f.manager.resolve_id("assets/hero.glb");
    EXPECT_EQ(hero.id, asset_id_from_guid(guid_n(1)));
    EXPECT_EQ(hero.guid, guid_n(1));
    EXPECT_EQ(f.manager.id_for("./assets//hero.glb"), hero.id) << "spellings of one path";
    EXPECT_EQ(f.manager.id_for("assets/hero.glb#mesh0"), asset_id_from_guid(guid_n(1), "#mesh0"));
    // No meta, a generated key, an unknown path: the path hash, as without a database.
    EXPECT_EQ(f.manager.id_for("assets/bare.png"), asset_id_from_path("assets/bare.png"));
    EXPECT_EQ(f.manager.id_for("dynamic/7#3"), asset_id_from_path("dynamic/7#3"));
    EXPECT_EQ(f.manager.id_for("assets/nope.glb"), asset_id_from_path("assets/nope.glb"));
    EXPECT_TRUE(f.manager.resolve_id("assets/bare.png").guid.is_null());
    // Without a database every id is the path hash.
    AssetManager plain;
    EXPECT_EQ(plain.id_for("assets/hero.glb"), asset_id_from_path("assets/hero.glb"));
}

TEST(AssetIdentity, ALoadedAssetKeepsItsIdAndSlotWhenTheFileMoves) {
    Fixture f;
    auto before = f.manager.load<Thing>("assets/hero.glb", make(7));
    ASSERT_TRUE(before.is_loaded());
    fs::create_directories(f.p.path() / "assets" / "props");
    fs::rename(f.p.path() / "assets/hero.glb", f.p.path() / "assets/props/hero.glb");
    fs::rename(f.p.path() / "assets/hero.glb.meta", f.p.path() / "assets/props/hero.glb.meta");
    ASSERT_TRUE(f.db->rescan().has_value());
    // The new path resolves to the same id: the cache hit needs no reload.
    int  reloads = 0;
    auto after = f.manager.load<Thing>("assets/props/hero.glb", [&](const fs::path&) -> std::expected<Thing, engine::core::Error> {
        ++reloads;
        return Thing{99};
    });
    EXPECT_EQ(reloads, 0);
    EXPECT_EQ(after.id(), before.id());
    EXPECT_EQ((*after).value, 7);
    EXPECT_EQ(f.manager.get<Thing>(f.manager.id_for("assets/props/hero.glb")).id(), before.id());
}

TEST(AssetIdentity, InvalidateByGuidFindsSlotsLoadedUnderAnyPathOrSubKey) {
    Fixture f;
    (void)f.manager.load<Thing>("assets/hero.glb", make(1));
    (void)f.manager.load<Thing>("assets/hero.glb#mesh0", make(2));
    (void)f.manager.load<Thing>("assets/bare.png", make(3));
    EXPECT_EQ(f.manager.count<Thing>(), 3U);
    EXPECT_EQ(f.manager.invalidate(guid_n(1)), 2U) << "the file and its sub-asset";
    EXPECT_EQ(f.manager.count<Thing>(), 1U);
    EXPECT_EQ(f.manager.invalidate(guid_n(77)), 0U);
    // By path as before, including a path with no identity.
    EXPECT_EQ(f.manager.invalidate("assets/bare.png"), 1U);
}

TEST(AssetIdentity, ASourceChangeRefreshesTheIndexBeforeDroppingTheCache) {
    Fixture f;
    auto old_slot = f.manager.load<Thing>("assets/hero.glb", make(1));
    ASSERT_TRUE(old_slot.is_loaded());
    // The file moves with its meta; the watcher reports the new path. The cache
    // knows the asset only under the old path: the index must be refreshed first
    // so the new path's GUID finds it.
    fs::create_directories(f.p.path() / "assets" / "props");
    fs::rename(f.p.path() / "assets/hero.glb", f.p.path() / "assets/props/hero.glb");
    fs::rename(f.p.path() / "assets/hero.glb.meta", f.p.path() / "assets/props/hero.glb.meta");
    EXPECT_FALSE(f.db->guid_of("assets/props/hero.glb").has_value()) << "the snapshot is still the old one";
    EXPECT_EQ(f.manager.source_changed("assets/props/hero.glb"), 1U);
    EXPECT_EQ(f.db->guid_of("assets/props/hero.glb"), guid_n(1));
    EXPECT_EQ(f.manager.count<Thing>(), 0U);
    // Without a database it is a plain path invalidation.
    AssetManager plain;
    (void)plain.load<Thing>("x.glb", make(1));
    EXPECT_EQ(plain.source_changed("x.glb"), 1U);
}

TEST(AssetIdentity, RefreshSourceByGuidDropsOnlyWhenTheFileChanged) {
    Fixture f;
    const fs::path file = f.p.path() / "assets/hero.glb";
    (void)f.manager.load<Thing>("assets/hero.glb", make(1));
    EXPECT_EQ(f.manager.refresh_source(guid_n(1), file), 0U) << "first sight";
    EXPECT_EQ(f.manager.refresh_source(guid_n(1), file), 0U) << "unchanged";
    f.p.write("assets/hero.glb", "glb, longer now");
    EXPECT_EQ(f.manager.refresh_source(guid_n(1), file), 1U);
    EXPECT_EQ(f.manager.refresh_source(guid_n(1), f.p.path() / "missing.glb"), 0U);
}

} // namespace
