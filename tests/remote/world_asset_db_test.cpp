// asset.info, asset.resolve and `guid` on asset.list rows (ROADMAP E2.1).

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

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

} // namespace
} // namespace quat::test
