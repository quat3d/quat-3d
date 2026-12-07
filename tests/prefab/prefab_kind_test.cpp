// `AssetKind::prefab` (ROADMAP E3.1): the double extension names it; a prefab gets a meta
// of its kind, lists as a prefab, and no other .json is mistaken for one.

#include <filesystem>

#include <gtest/gtest.h>

#include "asset_db/asset_db_support.hpp"
#include "engine/asset/asset_kind.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

using engine::asset::AssetKind;
using engine::asset::asset_kind_from_extension;
using nlohmann::json;

TEST(PrefabKind, TheDoubleExtensionNamesAPrefab) {
    EXPECT_EQ(asset_kind_from_extension("assets/units/rifleman.prefab.json"), AssetKind::prefab);
    EXPECT_EQ(asset_kind_from_extension("RIFLEMAN.PREFAB.JSON"), AssetKind::prefab) << "case-insensitive";
    EXPECT_EQ(asset_kind_from_extension("a.b.prefab.json"), AssetKind::prefab);
    EXPECT_EQ(asset_kind_from_extension("units.json"), AssetKind::data);
    EXPECT_EQ(asset_kind_from_extension("prefab.json"), AssetKind::data) << "a file called prefab.json has no stem to be a prefab";
    EXPECT_EQ(asset_kind_from_extension(".prefab.json"), AssetKind::data);
    EXPECT_EQ(asset_kind_from_extension("x.prefab.json.bak"), AssetKind::other);
    EXPECT_EQ(asset_kind_from_extension("x.prefab"), AssetKind::other);
    EXPECT_EQ(engine::asset::asset_kind_name(AssetKind::prefab), "prefab");
    EXPECT_EQ(engine::asset::asset_kind_from_name("prefab"), AssetKind::prefab);
    bool listed = false;
    for (const AssetKind k : engine::asset::asset_kinds()) listed = listed || k == AssetKind::prefab;
    EXPECT_TRUE(listed);
}

TEST(PrefabKind, APrefabFileGetsAPrefabMetaAndIsAnAsset) {
    quat::test::TempProject p("quat_prefab_kind");
    p.write("assets/units/u.prefab.json", R"({"format": 1, "nodes": []})");
    p.write("assets/units/data.json", "{}");
    engine::asset_db::AssetDatabase db(p.path());
    ASSERT_TRUE(db.scan(quat::test::plain_scan()).has_value());
    auto minted = engine::asset_db::asset_mint(db, json{{"path", "assets/units/u.prefab.json"}});
    ASSERT_TRUE(minted.has_value()) << minted.error().message;
    EXPECT_EQ((*minted)["kind"], "prefab");
    EXPECT_NE(p.read("assets/units/u.prefab.json.meta").find("\"kind\": \"prefab\""), std::string::npos);
    auto info = engine::asset_db::asset_info(db, json{{"path", "assets/units/u.prefab.json"}});
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ((*info)["kind"], "prefab");
    EXPECT_FALSE(info->contains("settings")) << "no import settings yet";
    // Import settings: none yet, so an import object must be empty.
    auto set = engine::asset_db::asset_set_import(db, json{{"path", "assets/units/u.prefab.json"}, {"import", {{"lods", 2}}}});
    EXPECT_FALSE(set.has_value());
    EXPECT_OK(engine::asset_db::asset_set_import(db, json{{"path", "assets/units/u.prefab.json"}, {"import", json::object()}}));
    // The meta of a prefab cannot be claimed by a plain data file, nor the other way round.
    p.write("assets/units/data.json.meta", quat::test::meta_text(quat::test::guid_n(7), "prefab"));
    ASSERT_TRUE(db.scan(quat::test::plain_scan()).has_value());
    EXPECT_FALSE(db.guid_of("assets/units/data.json").has_value()) << "a prefab meta on a data file does not parse";
}

} // namespace
