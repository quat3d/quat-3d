// game.json format 2 (ROADMAP G17.1): native modules, the MCP folder and the
// engine version range; format 1 files stay valid and may not use them.

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/project/game_project.hpp"
#include "engine/version.hpp"
#include "support/expect_ok.hpp"

namespace {

using nlohmann::json;
namespace project = engine::project;

json format2() {
    return json::parse(R"({
        "format": 2,
        "name": "Cozy Builder",
        "id": "dev.quat3d.cozy-builder",
        "version": "0.0.1",
        "start_scene": "assets/scenes/meadow.json",
        "modules": ["cozy_builder", "cozy_extras"],
        "mcp": "mcp",
        "engine": ">=0.1,<0.2"
    })");
}

std::string error_of(const json& doc) {
    auto p = project::parse_game_project(doc);
    return p ? std::string() : p.error().message;
}

TEST(GameProjectFormat2, ParsesModulesMcpAndEngine) {
    auto p = project::parse_game_project(format2());
    ASSERT_OK(p);
    EXPECT_EQ(p->format, 2);
    EXPECT_EQ(p->modules, (std::vector<std::string>{"cozy_builder", "cozy_extras"}));
    EXPECT_EQ(p->mcp, "mcp");
    EXPECT_EQ(p->engine, ">=0.1,<0.2");
    // Round trip through the writer.
    auto again = project::parse_game_project(project::game_project_json(*p));
    ASSERT_OK(again);
    EXPECT_EQ(again->modules, p->modules);
    EXPECT_EQ(again->engine, p->engine);
}

TEST(GameProjectFormat2, FormatOneMayNotUseTheNewKeys) {
    for (const char* key : {"modules", "mcp", "engine"}) {
        json doc = format2();
        doc["format"] = 1;
        for (const char* other : {"modules", "mcp", "engine"}) {
            if (std::string(other) != key) doc.erase(other);
        }
        EXPECT_NE(error_of(doc).find(std::string(key) + ": needs \"format\": 2"), std::string::npos)
            << error_of(doc);
    }
    json plain = format2();
    plain["format"] = 1;
    plain.erase("modules");
    plain.erase("mcp");
    plain.erase("engine");
    EXPECT_OK(project::parse_game_project(plain));
}

TEST(GameProjectFormat2, ValidatesEachKey) {
    json doc = format2();
    doc["modules"] = json::array({"Cozy"});
    EXPECT_NE(error_of(doc).find("modules: expected module names"), std::string::npos) << error_of(doc);
    doc["modules"] = json::array({"a", "a"});
    EXPECT_NE(error_of(doc).find("'a' is listed twice"), std::string::npos) << error_of(doc);
    doc = format2();
    doc["mcp"] = "../outside";
    EXPECT_NE(error_of(doc).find("mcp:"), std::string::npos) << error_of(doc);
    doc = format2();
    doc["engine"] = "^0.4";
    EXPECT_NE(error_of(doc).find("engine:"), std::string::npos) << error_of(doc);
}

// The one list of paths game.json names (#261): the loader checks them, the
// packager ships them.
TEST(GameProjectFormat2, ProjectPathsListsEveryReferencedPathInOrder) {
    engine::project::GameProject p;
    p.start_scene = "assets/scenes/main.json";
    p.icon = "icon.png";
    p.mcp = "mcp";
    p.content = {"assets/a", "b.txt"};
    const auto paths = engine::project::project_paths(p);
    ASSERT_EQ(paths.size(), 5U);
    using Role = engine::project::ProjectPath::Role;
    EXPECT_EQ(paths[0].role, Role::start_scene);
    EXPECT_EQ(paths[1].role, Role::icon);
    EXPECT_EQ(paths[2].role, Role::mcp);
    EXPECT_EQ(paths[2].path, "mcp");
    EXPECT_EQ(paths[3].field, "content[0]");
    EXPECT_EQ(paths[4].field, "content[1]");
    EXPECT_TRUE(engine::project::must_be_file(Role::start_scene));
    EXPECT_TRUE(engine::project::must_be_file(Role::icon));
    EXPECT_FALSE(engine::project::must_be_file(Role::mcp));
    EXPECT_FALSE(engine::project::must_be_file(Role::content));

    p.icon.clear();
    p.mcp.clear();
    p.content.clear();
    ASSERT_EQ(engine::project::project_paths(p).size(), 1U);
}

TEST(EngineRange, ComparatorsMustAllHold) {
    EXPECT_OK(project::check_engine_range(">=0.4,<0.5", 0, 4, 2));
    EXPECT_FALSE(project::check_engine_range(">=0.4,<0.5", 0, 5, 0));
    EXPECT_FALSE(project::check_engine_range(">=0.4,<0.5", 0, 3, 9));
    EXPECT_OK(project::check_engine_range("0.1.0", 0, 1, 0));
    EXPECT_OK(project::check_engine_range("=0.1", 0, 1, 0)); // PATCH defaults to 0
    EXPECT_FALSE(project::check_engine_range("=0.1", 0, 1, 1));
    EXPECT_OK(project::check_engine_range(">0.1.0, <=1.0", 1, 0, 0));
    auto e = project::check_engine_range(">=0.4,<0.5", 0, 1, 0);
    ASSERT_FALSE(e);
    EXPECT_NE(e.error().message.find("needs engine >=0.4,<0.5; this is quat-3d 0.1.0"),
              std::string::npos)
        << e.error().message;
    for (const char* bad : {"", "0", ">=x.1", ">=0.4,", "~0.4", "0.4.1.2", "=>0.4"}) {
        EXPECT_FALSE(project::validate_engine_range(bad)) << bad;
    }
}

// The in-tree games always build with the engine they sit in, so their
// "engine" range must accept its version: a version bump that the ranges do
// not follow would stop the samples (and the release's packaged
// coin-collector) from booting. docs/RELEASING.md lists the ranges as a bump step.
TEST(GameProjectFormat2, InTreeGamesAcceptThisEngine) {
    const std::filesystem::path root = QUAT_PROJECT_ROOT;
    std::vector<std::filesystem::path> games{root / "examples" / "sdk-consumer"};
    for (const auto& entry : std::filesystem::directory_iterator(root / "games")) {
        if (std::filesystem::is_regular_file(entry.path() / "game.json")) games.push_back(entry.path());
    }
    ASSERT_GE(games.size(), 2U) << "coin-collector and sdk-consumer";
    for (const std::filesystem::path& game : games) {
        std::ifstream in(game / "game.json");
        ASSERT_TRUE(in) << game;
        const json doc = json::parse(in, nullptr, false);
        ASSERT_FALSE(doc.is_discarded()) << game;
        auto p = project::parse_game_project(doc);
        ASSERT_OK(p) << game;
        EXPECT_OK(project::check_engine_range(p->engine, QUAT3D_VERSION_MAJOR, QUAT3D_VERSION_MINOR,
                                              QUAT3D_VERSION_PATCH))
            << game << ": \"engine\": \"" << p->engine << "\" must accept " << QUAT3D_VERSION_STRING;
    }
}

} // namespace
