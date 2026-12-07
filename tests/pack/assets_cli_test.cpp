// quat-assets (ROADMAP E2.3): `migrate --check` exits 1 until the project is
// migrated and 0 after, `migrate` is idempotent, `references` lists referrers.

#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/pack/assets_cli.hpp"
#include "support/temp_project.hpp"

namespace {

struct Result {
    int         code = 0;
    std::string out;
    std::string err;
};

Result run(std::vector<std::string> args) {
    std::ostringstream out;
    std::ostringstream err;
    const int          code = engine::pack::run_assets_cli(args, out, err);
    return {code, out.str(), err.str()};
}

struct Project {
    quat::test::TempProject p{"quat_assets_cli"};
    Project() {
        p.write("assets/audio/theme.ogg", "ogg");
        p.write("assets/scenes/level.json",
                R"({"version": 2, "entities": [{"name": "Music", "parent": -1, "audio_source": {"clip": "assets/audio/theme.ogg"}}]})");
    }
    [[nodiscard]] std::string dir() const { return p.path().string(); }
};

TEST(QuatAssets, CheckFailsUntilTheProjectIsMigratedThenPasses) {
    Project proj;
    const Result before = run({"migrate", "--check", "--project", proj.dir()});
    EXPECT_EQ(before.code, 1) << before.out << before.err;
    EXPECT_NE(before.out.find("would mint assets/audio/theme.ogg.meta"), std::string::npos) << before.out;
    EXPECT_NE(before.out.find("would rewrite assets/scenes/level.json (version 2 -> 3, 1 references)"), std::string::npos) << before.out;
    EXPECT_FALSE(proj.p.exists("assets/audio/theme.ogg.meta")) << "--check writes nothing";

    const Result migrate = run({"migrate", "--project", proj.dir()});
    EXPECT_EQ(migrate.code, 0) << migrate.err;
    EXPECT_NE(migrate.out.find("migrated"), std::string::npos);
    EXPECT_TRUE(proj.p.exists("assets/audio/theme.ogg.meta"));
    const std::string scene = proj.p.read("assets/scenes/level.json");
    EXPECT_NE(scene.find("\"guid\""), std::string::npos);

    const Result after = run({"migrate", "--check", "--project", proj.dir()});
    EXPECT_EQ(after.code, 0) << after.out;
    EXPECT_NE(after.out.find("up to date"), std::string::npos);
    EXPECT_EQ(run({"migrate", "--project", proj.dir()}).code, 0) << "idempotent";
    EXPECT_EQ(proj.p.read("assets/scenes/level.json"), scene);
}

TEST(QuatAssets, ReferencesListsTheScenesThatNameAnAsset) {
    Project proj;
    ASSERT_EQ(run({"migrate", "--project", proj.dir()}).code, 0);
    const Result r = run({"references", "assets/audio/theme.ogg", "--project", proj.dir()});
    ASSERT_EQ(r.code, 0) << r.err;
    const auto json = nlohmann::json::parse(r.out);
    ASSERT_EQ(json["scenes"].size(), 1U);
    EXPECT_EQ(json["scenes"][0]["scene"], "assets/scenes/level.json");
    // By GUID.
    const Result by_guid = run({"references", json["guid"].get<std::string>(), "--project", proj.dir()});
    EXPECT_EQ(by_guid.code, 0) << by_guid.err;
    EXPECT_EQ(nlohmann::json::parse(by_guid.out)["path"], "assets/audio/theme.ogg");
}

TEST(QuatAssets, UsageErrorsExitTwoAndFailuresThree) {
    Project proj;
    EXPECT_EQ(run({}).code, 2);
    EXPECT_EQ(run({"frobnicate"}).code, 2);
    EXPECT_EQ(run({"migrate", "--bogus"}).code, 2);
    EXPECT_EQ(run({"migrate", "--project"}).code, 2);
    EXPECT_EQ(run({"migrate", "--project", proj.dir() + "/missing"}).code, 2);
    EXPECT_EQ(run({"references", "--project", proj.dir()}).code, 2);
    EXPECT_EQ(run({"references", "assets/a.png", "extra", "--project", proj.dir()}).code, 2);
    EXPECT_EQ(run({"references", "../x", "--project", proj.dir()}).code, 3);
    const Result help = run({"--help"});
    EXPECT_EQ(help.code, 0);
    EXPECT_NE(help.out.find("quat-assets migrate"), std::string::npos);
}

} // namespace
