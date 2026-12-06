// The JSON surface behind asset.info / asset.resolve (remote, quat-mcp, Lua).

#include <string>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "support/temp_project.hpp"

namespace {

using namespace engine::asset_db;
using nlohmann::json;
using quat::test::guid_n;
using quat::test::meta_text;

struct Fixture {
    quat::test::TempProject p{"quat_adb_api"};
    AssetDatabase           db{p.path()};
    Fixture() {
        p.write("assets/a.png", "png");
        p.write("assets/a.png.meta", meta_text(guid_n(1), "texture"));
        p.write("assets/m.glb", "glb");
        p.write("assets/m.glb.meta",
                R"({"format":1,"guid":"000000000000a5a50000000000000002","kind":"model","import":{"lods":3}})");
        p.write("assets/bare.png", "png");
    }
};

TEST(AssetDbApi, InfoByPathAndByGuid) {
    Fixture f;
    auto    by_path = asset_info(f.db, json{{"path", "assets\\m.glb"}});
    ASSERT_TRUE(by_path.has_value()) << by_path.error().message;
    EXPECT_EQ((*by_path)["guid"], guid_to_string(guid_n(2)));
    EXPECT_EQ((*by_path)["path"], "assets/m.glb");
    EXPECT_EQ((*by_path)["kind"], "model");
    EXPECT_EQ((*by_path)["managed"], true);
    EXPECT_EQ((*by_path)["import"]["lods"], 3);
    auto by_guid = asset_info(f.db, json{{"guid", guid_to_string(guid_n(1)).substr(0, 16) + guid_to_string(guid_n(1)).substr(16)}});
    ASSERT_TRUE(by_guid.has_value()) << by_guid.error().message;
    EXPECT_EQ((*by_guid)["path"], "assets/a.png");
}

TEST(AssetDbApi, InfoOnAFileWithoutAMetaNeverMintsMintDoes) {
    Fixture f;
    auto    bare = asset_info(f.db, json{{"path", "assets/bare.png"}});
    ASSERT_TRUE(bare.has_value()) << bare.error().message;
    EXPECT_EQ((*bare)["managed"], false);
    EXPECT_TRUE((*bare)["guid"].is_null());
    EXPECT_EQ((*bare)["kind"], "texture");
    EXPECT_FALSE(f.p.exists("assets/bare.png.meta")) << "info alone never writes";
    auto minted = asset_mint(f.db, json{{"path", "assets/bare.png"}});
    ASSERT_TRUE(minted.has_value()) << minted.error().message;
    EXPECT_EQ((*minted)["created"], true);
    EXPECT_EQ((*minted)["guid"].get<std::string>().size(), 32U);
    EXPECT_TRUE(f.p.exists("assets/bare.png.meta"));
    auto info = asset_info(f.db, json{{"guid", (*minted)["guid"]}});
    ASSERT_TRUE(info.has_value()) << info.error().message;
    EXPECT_EQ((*info)["path"], "assets/bare.png");
    auto again = asset_mint(f.db, json{{"path", "assets/bare.png"}});
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ((*again)["created"], false);
    EXPECT_EQ((*again)["guid"], (*minted)["guid"]);
    EXPECT_FALSE(asset_mint(f.db, json::object()).has_value());
    EXPECT_FALSE(asset_mint(f.db, json{{"path", "assets/none.png"}}).has_value());
}

TEST(AssetDbApi, InfoErrorsNameTheProblem) {
    Fixture f;
    auto    none = asset_info(f.db, json::object());
    ASSERT_FALSE(none.has_value());
    EXPECT_EQ(none.error().kind, ApiError::Kind::invalid_params);
    EXPECT_FALSE(asset_info(f.db, json{{"path", "assets/a.png"}, {"guid", guid_to_string(guid_n(1))}}).has_value());
    EXPECT_FALSE(asset_info(f.db, json{{"path", "../x"}}).has_value());
    EXPECT_FALSE(asset_info(f.db, json{{"guid", "xyz"}}).has_value());
    EXPECT_FALSE(asset_info(f.db, json{{"path", "assets/a.png"}, {"colour", 1}}).has_value());
    auto missing = asset_info(f.db, json{{"path", "assets/nope.png"}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().kind, ApiError::Kind::not_found);
    auto unknown_guid = asset_info(f.db, json{{"guid", guid_to_string(guid_n(99))}});
    ASSERT_FALSE(unknown_guid.has_value());
    EXPECT_EQ(unknown_guid.error().kind, ApiError::Kind::not_found);
    EXPECT_FALSE(asset_info(f.db, json{{"guid", guid_to_string(guid_n(1))}, {"mint", true}}).has_value()) << "mint is asset_mint";
}

TEST(AssetDbApi, ResolveReportsEveryState) {
    Fixture f;
    const std::string g1 = guid_to_string(guid_n(1));
    auto              r = asset_resolve(f.db, json{{"refs", json::array({"guid:" + g1, "assets/m.glb", "assets/bare.png",
                                                                      json{{"guid", g1}, {"path", "assets/old/a.png"}},
                                                                      json{{"guid", guid_to_string(guid_n(99))}, {"path", "assets/gone.png"}},
                                                                      "assets/never.png"})}});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    const json& out = (*r)["resolved"];
    ASSERT_EQ(out.size(), 6U);
    EXPECT_EQ(out[0]["state"], "ok");
    EXPECT_EQ(out[0]["path"], "assets/a.png");
    EXPECT_EQ(out[1]["guid"], guid_to_string(guid_n(2)));
    EXPECT_EQ(out[2]["state"], "ok");
    EXPECT_TRUE(out[2]["guid"].is_null());
    EXPECT_EQ(out[2]["managed"], false);
    EXPECT_EQ(out[3]["state"], "stale_hint");
    EXPECT_EQ(out[3]["path"], "assets/a.png");
    EXPECT_EQ(out[4]["state"], "missing");
    EXPECT_EQ(out[5]["state"], "missing");
    EXPECT_FALSE(out[5].contains("kind"));
}

TEST(AssetDbApi, ResolveValidatesItsInput) {
    Fixture f;
    EXPECT_FALSE(asset_resolve(f.db, json::object()).has_value());
    EXPECT_FALSE(asset_resolve(f.db, json{{"refs", "assets/a.png"}}).has_value());
    EXPECT_FALSE(asset_resolve(f.db, json{{"refs", json::array({1})}}).has_value());
    EXPECT_FALSE(asset_resolve(f.db, json{{"refs", json::array({json::object()})}}).has_value());
    EXPECT_FALSE(asset_resolve(f.db, json{{"refs", json::array({"guid:short"})}}).has_value());
    auto bad = asset_resolve(f.db, json{{"refs", json::array({json{{"guid", "zz"}}})}});
    ASSERT_FALSE(bad.has_value());
    EXPECT_NE(bad.error().message.find("refs[0].guid"), std::string::npos) << bad.error().message;
    auto empty = asset_resolve(f.db, json{{"refs", json::array()}});
    ASSERT_TRUE(empty.has_value());
    EXPECT_TRUE((*empty)["resolved"].empty());
}

TEST(AssetDbApi, ReadCallsNeverWriteAnything) {
    Fixture f;
    f.p.write("assets/copy/a.png", "png");
    f.p.write("assets/copy/a.png.meta", f.p.read("assets/a.png.meta")); // a copy: duplicate GUID
    const std::string a = f.p.read("assets/a.png.meta");
    const std::string m = f.p.read("assets/m.glb.meta");
    const std::string copy = f.p.read("assets/copy/a.png.meta");
    auto              info = asset_info(f.db, json{{"path", "assets/copy/a.png"}});
    ASSERT_TRUE(info.has_value()) << info.error().message;
    EXPECT_NE((*info)["guid"], guid_to_string(guid_n(1))) << "reported under a stand-in";
    ASSERT_TRUE((*info).contains("warnings"));
    EXPECT_TRUE(asset_info(f.db, json{{"path", "assets/a.png"}}).has_value());
    EXPECT_TRUE(asset_resolve(f.db, json{{"refs", json::array({"assets/copy/a.png", "assets/m.glb"})}}).has_value());
    EXPECT_EQ(f.p.read("assets/a.png.meta"), a);
    EXPECT_EQ(f.p.read("assets/m.glb.meta"), m);
    EXPECT_EQ(f.p.read("assets/copy/a.png.meta"), copy);
    EXPECT_FALSE(f.p.exists(".quat")) << "no cache either";
    EXPECT_FALSE(f.p.exists("assets/bare.png.meta"));
    // Writing is asset_mint's job: it gives the copy its own GUID.
    auto minted = asset_mint(f.db, json{{"path", "assets/copy/a.png"}});
    ASSERT_TRUE(minted.has_value()) << minted.error().message;
    EXPECT_NE(f.p.read("assets/copy/a.png.meta"), copy);
    EXPECT_EQ(f.p.read("assets/a.png.meta"), a);
}

TEST(AssetDbApi, CaseCollisionIsAnErrorNotTheWinnersGuid) {
    quat::test::TempProject p("quat_adb_apicase");
    p.write("assets/Tex.png", "A");
    p.write("assets/tex.png", "b");
    std::size_t count = 0;
    for (const auto& e : std::filesystem::directory_iterator(p.path() / "assets")) count += e.is_regular_file() ? 1 : 0;
    if (count != 2) GTEST_SKIP() << "a case-insensitive volume holds one of the two files";
    p.write("assets/Tex.png.meta", meta_text(guid_n(1), "texture"));
    p.write("assets/tex.png.meta", meta_text(guid_n(2), "texture"));
    AssetDatabase db(p.path());
    EXPECT_TRUE(asset_info(db, json{{"path", "assets/Tex.png"}}).has_value());
    auto loser = asset_info(db, json{{"path", "assets/tex.png"}});
    ASSERT_FALSE(loser.has_value());
    EXPECT_NE(loser.error().message.find("only in case"), std::string::npos) << loser.error().message;
    EXPECT_FALSE(asset_mint(db, json{{"path", "assets/tex.png"}}).has_value());
}

TEST(AssetDbApi, SharedDatabaseIsOnePerProject) {
    Fixture f;
    EXPECT_EQ(shared_database(f.p.path()).get(), shared_database(f.p.path() / ".").get());
    quat::test::TempProject other("quat_adb_api2");
    EXPECT_NE(shared_database(f.p.path()).get(), shared_database(other.path()).get());
}

} // namespace
