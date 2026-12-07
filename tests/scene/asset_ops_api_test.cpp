// asset.move / asset.delete / asset.duplicate (ROADMAP E2.5): the JSON surface
// behind the remote methods, the quat-mcp tools and the Lua `assets` table.
// Deleting refuses while scenes or scripts reference the asset.

#include <filesystem>
#include <string>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "asset_db/asset_db_support.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "engine/scene/asset_ops_api.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::asset_db::ApiError;
using nlohmann::json;
using quat::test::guid_n;
using quat::test::meta_text;

[[nodiscard]] std::string g(std::uint64_t n) { return engine::asset_db::guid_to_string(guid_n(n)); }

struct Project {
    quat::test::TempProject p{"quat_assetops_api"};
    Project() {
        p.write("assets/audio/theme.ogg", "ogg");
        p.write("assets/audio/theme.ogg.meta", meta_text(guid_n(1), "audio"));
        p.write("assets/audio/unused.ogg", "ogg2");
        p.write("assets/audio/unused.ogg.meta", meta_text(guid_n(2), "audio"));
        p.write("assets/props/crate.png", "png");
        p.write("assets/props/crate.png.meta", meta_text(guid_n(3), "texture"));
        p.write("assets/scenes/level.json",
                R"({"version": 3, "entities": [{"name": "Music", "parent": -1,
                    "audio_source": {"clip": {"guid": ")" + g(1) + R"(", "path": "assets/audio/theme.ogg"}}},
                    {"name": "Crate", "parent": -1, "decal": {"albedo": "assets/props/crate.png"}}]})");
        p.write("assets/scripts/play.lua", "play(\"assets/audio/theme.ogg\")");
    }
};

TEST(AssetOpsApi, MoveCarriesTheMetaAndReportsEveryAsset) {
    Project p;
    auto    r = engine::scene::asset_move_call(p.p.path(), json{{"from", "assets/props"}, {"to", "assets/stuff"}});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    ASSERT_EQ((*r)["moved"].size(), 1U);
    EXPECT_EQ((*r)["moved"][0]["guid"], g(3));
    EXPECT_EQ((*r)["moved"][0]["to"], "assets/stuff/crate.png");
    EXPECT_TRUE(p.p.exists("assets/stuff/crate.png.meta"));
    // The scene's reference by path is a path-only one, so it is the GUID-bearing one that follows.
    auto file = engine::scene::asset_move_call(p.p.path(), json{{"from", "assets/audio/theme.ogg"}, {"to", "assets/audio/main.ogg"}});
    ASSERT_TRUE(file.has_value()) << file.error().message;
    EXPECT_TRUE(p.p.exists("assets/audio/main.ogg.meta"));
    // Errors name the argument.
    auto exists = engine::scene::asset_move_call(p.p.path(), json{{"from", "assets/audio/main.ogg"}, {"to", "assets/audio/unused.ogg"}});
    ASSERT_FALSE(exists.has_value());
    EXPECT_EQ(exists.error().kind, ApiError::Kind::invalid_params);
    EXPECT_NE(exists.error().message.find("already exists"), std::string::npos);
    auto missing = engine::scene::asset_move_call(p.p.path(), json{{"from", "assets/none.ogg"}, {"to", "assets/x.ogg"}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().kind, ApiError::Kind::not_found);
    EXPECT_FALSE(engine::scene::asset_move_call(p.p.path(), json{{"from", "assets/a"}}).has_value());
    EXPECT_FALSE(engine::scene::asset_move_call(p.p.path(), json{{"from", "a"}, {"to", "b"}, {"x", 1}}).has_value());
}

TEST(AssetOpsApi, DeleteRefusesWhileReferencedAndListsTheReferrers) {
    Project p;
    auto    r = engine::scene::asset_delete_call(p.p.path(), json{{"path", "assets/audio/theme.ogg"}});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ((*r)["deleted"], false);
    EXPECT_TRUE(p.p.exists("assets/audio/theme.ogg")) << "nothing touched";
    ASSERT_EQ((*r)["referenced_by"]["scenes"].size(), 1U);
    EXPECT_EQ((*r)["referenced_by"]["scenes"][0]["scene"], "assets/scenes/level.json");
    EXPECT_NE((*r)["referenced_by"]["scenes"][0]["sites"][0].get<std::string>().find("audio_source.clip"), std::string::npos);
    ASSERT_EQ((*r)["referenced_by"]["scripts"].size(), 1U);
    EXPECT_EQ((*r)["referenced_by"]["scripts"][0], "assets/scripts/play.lua");
    // By GUID, forced: gone, the referrers still reported.
    auto forced = engine::scene::asset_delete_call(p.p.path(), json{{"guid", g(1)}, {"force", true}});
    ASSERT_TRUE(forced.has_value()) << forced.error().message;
    EXPECT_EQ((*forced)["deleted"], true);
    EXPECT_FALSE(p.p.exists("assets/audio/theme.ogg"));
    EXPECT_FALSE(p.p.exists("assets/audio/theme.ogg.meta"));
    EXPECT_EQ((*forced)["referenced_by"]["scenes"].size(), 1U);
    EXPECT_TRUE(p.p.exists(".quat/trash/" + (*forced)["trash"].get<std::string>() + "/assets/audio/theme.ogg")) << "kept in the trash";
}

TEST(AssetOpsApi, DeletingAnUnreferencedAssetOrAFolderNeedsNoForce) {
    Project p;
    auto    one = engine::scene::asset_delete_call(p.p.path(), json{{"path", "assets/audio/unused.ogg"}});
    ASSERT_TRUE(one.has_value()) << one.error().message;
    EXPECT_EQ((*one)["deleted"], true);
    EXPECT_EQ((*one)["assets"][0]["guid"], g(2));
    // A folder is referenced when something outside it names anything inside.
    auto props = engine::scene::asset_delete_call(p.p.path(), json{{"path", "assets/props"}});
    ASSERT_TRUE(props.has_value());
    EXPECT_EQ((*props)["deleted"], false) << "the scene names crate.png by path";
    auto scenes = engine::scene::asset_delete_call(p.p.path(), json{{"path", "assets/scenes"}});
    ASSERT_TRUE(scenes.has_value()) << scenes.error().message;
    EXPECT_EQ((*scenes)["deleted"], true) << "scenes inside the deleted folder do not count";
    EXPECT_FALSE(p.p.exists("assets/scenes"));
}

TEST(AssetOpsApi, DeleteArgumentErrorsAreSpecific) {
    Project p;
    EXPECT_FALSE(engine::scene::asset_delete_call(p.p.path(), json::object()).has_value());
    EXPECT_FALSE(engine::scene::asset_delete_call(p.p.path(), json{{"path", "assets/a"}, {"guid", g(1)}}).has_value());
    EXPECT_FALSE(engine::scene::asset_delete_call(p.p.path(), json{{"path", "../x"}}).has_value());
    EXPECT_FALSE(engine::scene::asset_delete_call(p.p.path(), json{{"guid", "nope"}}).has_value());
    auto none = engine::scene::asset_delete_call(p.p.path(), json{{"guid", g(99)}});
    ASSERT_FALSE(none.has_value());
    EXPECT_EQ(none.error().kind, ApiError::Kind::not_found);
    EXPECT_FALSE(engine::scene::asset_delete_call(p.p.path(), json{{"path", "assets/audio/unused.ogg"}, {"force", "yes"}}).has_value());
}

TEST(AssetOpsApi, DuplicateMakesIndependentAssets) {
    Project p;
    auto    r = engine::scene::asset_duplicate_call(p.p.path(), json{{"from", "assets/audio/theme.ogg"}, {"to", "assets/audio/theme2.ogg"}});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    ASSERT_EQ((*r)["created"].size(), 1U);
    EXPECT_NE((*r)["created"][0]["guid"], g(1));
    EXPECT_EQ((*r)["created"][0]["from"], "assets/audio/theme.ogg");
    EXPECT_TRUE(p.p.exists("assets/audio/theme.ogg"));
    EXPECT_EQ(p.p.read("assets/audio/theme2.ogg"), "ogg");
    EXPECT_FALSE(engine::scene::asset_duplicate_call(p.p.path(), json{{"from", "assets/audio/theme.ogg"}, {"to", "assets/audio/unused.ogg"}}).has_value());
}

TEST(AssetOpsApi, AssetsAtListsAFoldersAssetsOrTheUnmanagedFile) {
    Project p;
    const auto db = engine::asset_db::shared_database(p.p.path());
    ASSERT_OK(engine::asset_db::refresh(*db));
    const auto audio = engine::scene::assets_at(*db, "assets/audio");
    ASSERT_EQ(audio.size(), 2U);
    EXPECT_EQ(audio[0], "assets/audio/theme.ogg");
    p.p.write("assets/audio/bare.ogg", "x");
    ASSERT_OK(engine::asset_db::refresh(*db));
    EXPECT_EQ(engine::scene::assets_at(*db, "assets/audio/bare.ogg"), (std::vector<std::string>{"assets/audio/bare.ogg"}));
}

} // namespace
