// asset.info, asset.resolve and `guid` on asset.list rows (ROADMAP E2.1).

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "remote/world_fixture.hpp"
#include "support/temp_dir.hpp"

namespace quat::test {
namespace {

namespace fs = std::filesystem;
namespace rc = engine::remote::rpc_code;

constexpr const char* k_guid_a = "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1";
constexpr const char* k_guid_m = "00000000000000000000000000000002";

class AssetDbCommands : public WorldCommands {
protected:
    TempDir project{"asset-db"};
    std::vector<fs::path> reloaded; // asset.reload's cache work, recorded

    void put(const std::string& relative, const std::string& content) {
        const fs::path p = project.path() / relative;
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary | std::ios::trunc) << content;
    }

    [[nodiscard]] std::string project_text(const std::string& relative) const {
        std::ifstream in(project.path() / relative, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    void SetUp() override {
        services.project_root = [this] { return project.path(); };
        services.reload_model = [this](const fs::path& p) {
            reloaded.push_back(p);
            return std::size_t{2};
        };
        register_commands();
        put("assets/a.png", "png");
        put("assets/a.png.meta", std::string(R"({"format":1,"guid":")") + k_guid_a + R"(","kind":"texture"})");
        put("assets/m.glb", "glb");
        put("assets/m.glb.meta",
            std::string(R"({"format":1,"guid":")") + k_guid_m + R"(","kind":"model","import":{"lods":3}})");
        put("assets/bare.wav", "wav");
    }
};

TEST_F(AssetDbCommands, InfoReportsIdentityKindAndImportSettings) {
    const Json by_path = ok("asset.info", {{"path", "assets/m.glb"}});
    EXPECT_EQ(by_path["guid"], k_guid_m);
    EXPECT_EQ(by_path["kind"], "model");
    EXPECT_EQ(by_path["import"]["lods"], 3);
    const Json by_guid = ok("asset.info", {{"guid", k_guid_a}});
    EXPECT_EQ(by_guid["path"], "assets/a.png");
}

TEST_F(AssetDbCommands, InfoNeverMintsButMintDoes) {
    const Json bare = ok("asset.info", {{"path", "assets/bare.wav"}});
    EXPECT_EQ(bare["managed"], false);
    EXPECT_TRUE(bare["guid"].is_null());
    EXPECT_FALSE(fs::exists(project.path() / "assets/bare.wav.meta"));
    const Json minted = ok("asset.mint", {{"path", "assets/bare.wav"}});
    EXPECT_EQ(minted["created"], true);
    EXPECT_EQ(minted["kind"], "audio");
    EXPECT_EQ(minted["guid"].get<std::string>().size(), 32U);
    EXPECT_TRUE(fs::exists(project.path() / "assets/bare.wav.meta"));
    EXPECT_EQ(ok("asset.mint", {{"path", "assets/bare.wav"}})["created"], false);
    EXPECT_EQ(ok("asset.mint", {{"path", "assets/bare.wav"}})["guid"], minted["guid"]);
    err("asset.mint", {{"path", "assets/missing.wav"}}, rc::failed);
    err("asset.mint", Json::object(), rc::invalid_params);
    EXPECT_EQ(ok("asset.info", {{"guid", minted["guid"]}})["path"], "assets/bare.wav");
}

TEST_F(AssetDbCommands, MoveDuplicateAndDeleteGoThroughTheDatabase) {
    const Json moved = ok("asset.move", {{"from", "assets/a.png"}, {"to", "assets/b.png"}});
    EXPECT_EQ(moved["moved"][0]["guid"], k_guid_a);
    EXPECT_EQ(moved["moved"][0]["to"], "assets/b.png");
    EXPECT_TRUE(fs::exists(project.path() / "assets/b.png.meta"));
    EXPECT_EQ(ok("asset.info", {{"guid", k_guid_a}})["path"], "assets/b.png");
    err("asset.move", {{"from", "assets/b.png"}, {"to", "assets/m.glb"}}, rc::invalid_params);
    err("asset.move", {{"from", "assets/nope.png"}, {"to", "assets/x.png"}}, rc::not_found);
    err("asset.move", {{"from", "assets/b.png"}}, rc::invalid_params);
    const Json copy = ok("asset.duplicate", {{"from", "assets/b.png"}, {"to", "assets/c.png"}});
    EXPECT_NE(copy["created"][0]["guid"], k_guid_a);
    const Json gone = ok("asset.delete", {{"path", "assets/c.png"}});
    EXPECT_EQ(gone["deleted"], true);
    EXPECT_FALSE(fs::exists(project.path() / "assets/c.png"));
    err("asset.delete", Json::object(), rc::invalid_params);
    err("asset.delete", {{"guid", "00000000000000000000000000000099"}}, rc::not_found);
}

TEST_F(AssetDbCommands, SetImportStoresValidatedOverridesAndReportsTheCook) {
    const Json r = ok("asset.set_import", {{"path", "assets/m.glb"}, {"import", {{"lods", 2}, {"scale", 1}}}});
    EXPECT_EQ(r["guid"], k_guid_m);
    EXPECT_EQ(r["import"], (Json{{"lods", 2}}));
    EXPECT_EQ(r["changed"], true);
    EXPECT_EQ(r["settings"]["lods"], 2);
    EXPECT_EQ(r["cook"], "uncooked");
    EXPECT_EQ(r["stale"], false);
    EXPECT_EQ(ok("asset.info", {{"guid", k_guid_m}})["import"], (Json{{"lods", 2}}));
    EXPECT_EQ(ok("asset.set_import", {{"guid", k_guid_m}, {"import", {{"lods", 2}}}})["changed"], false);
    // Errors name the field and the known keys; a schema problem is invalid_params.
    const std::string unknown = err("asset.set_import", {{"path", "assets/m.glb"}, {"import", {{"lod", 2}}}}, rc::invalid_params);
    EXPECT_NE(unknown.find("known:"), std::string::npos) << unknown;
    err("asset.set_import", {{"path", "assets/m.glb"}, {"import", {{"lods", 99}}}}, rc::invalid_params);
    err("asset.set_import", {{"path", "assets/a.png"}, {"import", {{"nope", 1}}}}, rc::invalid_params);
    err("asset.set_import", {{"path", "assets/nope.glb"}, {"import", Json::object()}}, rc::not_found);
    err("asset.set_import", {{"path", "assets/bare.wav"}, {"import", Json::object()}}, rc::not_found);
    err("asset.set_import", {{"path", "assets/m.glb"}}, rc::invalid_params);
    // A job id that does not exist, and the empty listing.
    err("asset.cook_job", {{"id", "cook-424242"}}, rc::not_found);
    EXPECT_TRUE(ok("asset.cook_job", Json::object())["jobs"].is_array());
}

TEST_F(AssetDbCommands, InfoErrorsUseTheRightCodes) {
    EXPECT_NE(err("asset.info", Json::object(), rc::invalid_params).find("exactly one"), std::string::npos);
    err("asset.info", {{"path", "../etc/passwd"}}, rc::invalid_params);
    err("asset.info", {{"path", "assets/nope.png"}}, rc::not_found);
    err("asset.info", {{"guid", "00000000000000000000000000000099"}}, rc::not_found);
}

TEST_F(AssetDbCommands, ResolveFollowsMovedAssetsByGuid) {
    fs::create_directories(project.path() / "assets" / "moved");
    fs::rename(project.path() / "assets/a.png", project.path() / "assets/moved/a.png");
    fs::rename(project.path() / "assets/a.png.meta", project.path() / "assets/moved/a.png.meta");
    const Json out = ok("asset.resolve", {{"refs", Json::array({Json{{"guid", k_guid_a}, {"path", "assets/a.png"}},
                                                               "assets/m.glb", "assets/gone.png"})}});
    const Json& r = out["resolved"];
    ASSERT_EQ(r.size(), 3U);
    EXPECT_EQ(r[0]["state"], "stale_hint");
    EXPECT_EQ(r[0]["path"], "assets/moved/a.png");
    EXPECT_EQ(r[1]["state"], "ok");
    EXPECT_EQ(r[1]["guid"], k_guid_m);
    EXPECT_EQ(r[2]["state"], "missing");
    err("asset.resolve", {{"refs", "assets/a.png"}}, rc::invalid_params);
}

TEST_F(AssetDbCommands, ListRowsCarryTheGuidOfManagedAssets) {
    const Json out = ok("asset.list");
    bool       saw_a = false;
    bool       saw_bare = false;
    for (const Json& row : out["assets"]) {
        if (row["path"] == "assets/a.png") {
            saw_a = true;
            EXPECT_EQ(row["guid"], k_guid_a);
        }
        if (row["path"] == "assets/bare.wav") {
            saw_bare = true;
            EXPECT_FALSE(row.contains("guid")) << "no .meta, no guid";
        }
    }
    EXPECT_TRUE(saw_a);
    EXPECT_TRUE(saw_bare);
}

TEST_F(AssetDbCommands, ReadMethodsLeaveTheProjectUntouched) {
    put("assets/copy/a.png", "png");
    put("assets/copy/a.png.meta", project_text("assets/a.png.meta"));
    const std::string a = project_text("assets/a.png.meta");
    const std::string copy = project_text("assets/copy/a.png.meta");
    (void)ok("asset.list");
    (void)ok("asset.info", {{"path", "assets/copy/a.png"}});
    (void)ok("asset.resolve", {{"refs", Json::array({"assets/copy/a.png"})}});
    EXPECT_EQ(project_text("assets/a.png.meta"), a);
    EXPECT_EQ(project_text("assets/copy/a.png.meta"), copy);
    EXPECT_FALSE(fs::exists(project.path() / ".quat"));
    EXPECT_FALSE(fs::exists(project.path() / "assets/bare.wav.meta"));
}

TEST_F(AssetDbCommands, MigrateAndReferencesWorkOnTheWholeProject) {
    put("assets/scenes/level.json",
        R"({"version": 2, "entities": [{"name": "Music", "audio_source": {"clip": "assets/audio/theme.ogg"}}]})");
    put("assets/audio/theme.ogg", "ogg");
    const Json dry = ok("asset.migrate");
    EXPECT_EQ(dry["dry_run"], true);
    EXPECT_EQ(dry["changed"], true);
    EXPECT_EQ(dry["scenes"][0]["path"], "assets/scenes/level.json");
    EXPECT_EQ(dry["scenes"][0]["references"], 1);
    EXPECT_FALSE(fs::exists(project.path() / "assets/audio/theme.ogg.meta")) << "the default is a dry run";
    const Json run = ok("asset.migrate", {{"dry_run", false}});
    EXPECT_EQ(run["dry_run"], false);
    EXPECT_TRUE(fs::exists(project.path() / "assets/audio/theme.ogg.meta"));
    EXPECT_EQ(ok("asset.migrate")["changed"], false) << "idempotent";
    const Json refs = ok("asset.references", {{"path", "assets/audio/theme.ogg"}});
    ASSERT_EQ(refs["scenes"].size(), 1U);
    EXPECT_EQ(refs["scenes"][0]["scene"], "assets/scenes/level.json");
    EXPECT_EQ(refs["scenes"][0]["sites"][0], "entities[0] 'Music' audio_source.clip");
    EXPECT_EQ(ok("asset.references", {{"guid", refs["guid"]}})["path"], "assets/audio/theme.ogg");
    err("asset.references", Json::object(), rc::invalid_params);
    err("asset.references", {{"guid", "00000000000000000000000000000099"}}, rc::not_found);
    err("asset.migrate", {{"dry_run", "yes"}}, rc::invalid_params);
}

TEST_F(AssetDbCommands, ReloadFindsAModelByGuidWhereverItIsNow) {
    put("assets/hero.glb", "glb");
    put("assets/hero.glb.meta", R"({"format":1,"guid":"00000000000000000000000000000077","kind":"model"})");
    fs::create_directories(project.path() / "assets" / "props");
    fs::rename(project.path() / "assets/hero.glb", project.path() / "assets/props/hero.glb");
    fs::rename(project.path() / "assets/hero.glb.meta", project.path() / "assets/props/hero.glb.meta");
    const Json out = ok("asset.reload", {{"guid", "00000000000000000000000000000077"}});
    EXPECT_EQ(out["path"], "assets/props/hero.glb");
    EXPECT_EQ(out["guid"], "00000000000000000000000000000077");
    EXPECT_EQ(out["dropped"], 2);
    ASSERT_EQ(reloaded.size(), 1U);
    EXPECT_EQ(reloaded[0].filename(), "hero.glb");
    // By path still works, and reports the GUID; both together, or an unknown GUID, are errors.
    EXPECT_EQ(ok("asset.reload", {{"path", "assets/props/hero.glb"}})["guid"], "00000000000000000000000000000077");
    err("asset.reload", {{"path", "assets/props/hero.glb"}, {"guid", "00000000000000000000000000000077"}}, rc::invalid_params);
    err("asset.reload", {{"guid", "00000000000000000000000000000099"}}, rc::not_found);
    err("asset.reload", {{"guid", "zz"}}, rc::invalid_params);
}

} // namespace
} // namespace quat::test
