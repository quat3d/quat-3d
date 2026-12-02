// Project authoring over remote (issue #335): input.define / input.remove on
// the project's action map, project.set on game.json, asset.read_text /
// asset.write_text confined to assets/data/, and project.build {project}.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/input/actions.hpp"
#include "engine/project/game_project.hpp"
#include "remote/world_fixture.hpp"
#include "support/temp_project.hpp"

namespace {

namespace code = engine::remote::rpc_code;
namespace project = engine::project;
using quat::test::Json;

bool contains(const std::string& s, const std::string& part) {
    return s.find(part) != std::string::npos;
}

class ProjectAuthoring : public quat::test::WorldCommands {
protected:
    quat::test::TempProject           root{"quat_project_authoring"};
    engine::input::Actions            actions{engine::input::default_action_map()};
    std::optional<project::GameProject> game;
    std::vector<engine::remote::ProjectBuildParams> builds;

    void SetUp() override {
        root.write("game.json", quat::test::game_json());
        root.write("assets/scenes/main.json", "{}");
        auto loaded = project::load_game_project(root.path());
        ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
        game = *loaded;
        services.project_root = [this] { return root.path(); };
        services.actions = &actions;
        services.game_project = [this]() -> std::optional<engine::remote::GameProjectInfo> {
            if (!game) return std::nullopt;
            return engine::remote::GameProjectInfo{root.path(), *game};
        };
        services.game_project_updated = [this](const project::GameProject& p) { game = p; };
        services.project_build = [this](const engine::remote::ProjectBuildParams& p)
            -> std::expected<std::uint64_t, engine::core::Error> {
            builds.push_back(p);
            return builds.size();
        };
        register_commands();
    }

    [[nodiscard]] Json project_map() const {
        return Json::parse(root.read("assets/input/actions.json"), nullptr, false);
    }
};

TEST_F(ProjectAuthoring, DefineAndRemoveActionsAndContexts) {
    const Json r = ok("input.define",
                      {{"context", {{"name", "build_mode"}, {"exclusive", true}}},
                       {"action", {{"name", "rotate_piece"}, {"type", "button"}, {"context", "build_mode"},
                                   {"bindings", {"key:r"}}}}});
    EXPECT_EQ(r["file"], "assets/input/actions.json");
    EXPECT_EQ(r["action"]["replaced"], false);
    EXPECT_EQ(r["context"]["replaced"], false);
    // The live map has it, merged over the engine defaults.
    ASSERT_GE(actions.find("rotate_piece"), 0);
    EXPECT_GE(actions.find("jump"), 0);
    const Json file = project_map();
    ASSERT_TRUE(file.is_object()) << root.read("assets/input/actions.json");
    EXPECT_EQ(file["actions"].size(), 1U);
    // The canonical file also declares "default" (every map has it).
    ASSERT_EQ(file["contexts"].size(), 2U);
    EXPECT_EQ(file["contexts"][1]["name"], "build_mode");
    EXPECT_EQ(file["contexts"][1]["exclusive"], true);

    // Replacing keeps one entry; the binding changes.
    const Json again = ok("input.define", {{"action", {{"name", "rotate_piece"}, {"type", "button"},
                                                       {"context", "build_mode"},
                                                       {"bindings", {"key:t"}}}}});
    EXPECT_EQ(again["action"]["replaced"], true);
    EXPECT_EQ(project_map()["actions"].size(), 1U);

    // A context still in use cannot go; the action first.
    EXPECT_TRUE(contains(err("input.remove", {{"context", "build_mode"}}, code::invalid_params),
                         "action 'rotate_piece': unknown context 'build_mode'"));
    ok("input.remove", {{"action", "rotate_piece"}, {"context", "build_mode"}});
    EXPECT_LT(actions.find("rotate_piece"), 0);
    EXPECT_TRUE(project_map()["actions"].empty());
}

TEST_F(ProjectAuthoring, DefineValidatesTheWholeMapAndWritesNothingOnError) {
    EXPECT_TRUE(contains(err("input.define",
                             {{"action", {{"name", "dash"}, {"type", "button"}, {"context", "nowhere"}}}},
                             code::invalid_params),
                         "unknown context 'nowhere'"));
    EXPECT_FALSE(root.exists("assets/input/actions.json"));
    EXPECT_TRUE(contains(err("input.define",
                             {{"action", {{"name", "dash"}, {"type", "button"}, {"bindings", {"key:not_a_key"}}}}},
                             code::invalid_params),
                         "unknown key 'not_a_key'"));
    EXPECT_TRUE(contains(err("input.define", {{"action", {{"name", "dash"}}}}, code::invalid_params), "type"));
    EXPECT_TRUE(contains(err("input.define", {{"action", {{"type", "button"}}}}, code::invalid_params),
                         "action: expected an object with a string `name`"));
    EXPECT_TRUE(contains(err("input.define", Json::object(), code::invalid_params), "give `action`"));
    EXPECT_TRUE(contains(err("input.remove", {{"action", "jump"}}, code::invalid_params),
                         "engine default action"));
    EXPECT_FALSE(root.exists("assets/input/actions.json"));
}

TEST_F(ProjectAuthoring, ProjectSetValidatesWritesAndUpdatesTheLiveProject) {
    root.write("assets/icon.png", "png");
    const Json r = ok("project.set", {{"version", "1.3.0"}, {"window", {{"width", 1920}}}, {"icon", "assets/icon.png"}});
    EXPECT_EQ(r["game"]["version"], "1.3.0");
    EXPECT_EQ(game->version, "1.3.0");
    EXPECT_EQ(game->window.width, 1920);
    EXPECT_EQ(game->window.height, 720); // merged, not replaced
    auto reloaded = project::load_game_project(root.path());
    ASSERT_TRUE(reloaded.has_value()) << reloaded.error().message;
    EXPECT_EQ(reloaded->icon, "assets/icon.png");

    // null removes an optional field.
    ok("project.set", {{"icon", nullptr}});
    EXPECT_TRUE(game->icon.empty());

    const std::string before = root.read("game.json");
    EXPECT_TRUE(contains(err("project.set", {{"version", "one"}}, code::invalid_params), "version"));
    EXPECT_TRUE(contains(err("project.set", {{"start_scene", "assets/scenes/missing.json"}}, code::invalid_params),
                         "start_scene"));
    EXPECT_TRUE(contains(err("project.set", {{"colour", "red"}}, code::invalid_params), "colour"));
    EXPECT_TRUE(contains(err("project.set", {{"format", 2}}, code::invalid_params), "format"));
    EXPECT_EQ(root.read("game.json"), before); // nothing written on error
    EXPECT_EQ(game->version, "1.3.0");
}

TEST_F(ProjectAuthoring, DataFilesAreConfinedToAssetsData) {
    const Json w = ok("asset.write_text", {{"path", "assets/data/units.json"}, {"text", R"({"hp": 10})"}});
    EXPECT_EQ(w["created"], true);
    EXPECT_EQ(w["bytes"], 10);
    const Json r = ok("asset.read_text", {{"path", "assets/data/units.json"}});
    EXPECT_EQ(r["text"], R"({"hp": 10})");
    EXPECT_EQ(ok("asset.write_text", {{"path", "assets/data/units.json"}, {"text", "{}"}})["created"], false);
    ok("asset.write_text", {{"path", "assets/data/dialogue/intro.md"}, {"text", "# Hello"}});
    EXPECT_EQ(root.read("assets/data/dialogue/intro.md"), "# Hello");

    EXPECT_TRUE(contains(err("asset.write_text", {{"path", "assets/scripts/x.json"}, {"text", "{}"}}, code::invalid_params),
                         "outside assets/data/"));
    EXPECT_TRUE(contains(err("asset.write_text", {{"path", "assets/data/../../game.json"}, {"text", "{}"}},
                             code::invalid_params),
                         "path"));
    EXPECT_TRUE(contains(err("asset.write_text", {{"path", "assets/data/run.lua"}, {"text", "x"}}, code::invalid_params),
                         ".json, .txt, .csv or .md"));
    EXPECT_TRUE(contains(err("asset.write_text", {{"path", "assets/data/bad.json"}, {"text", "{oops"}}, code::invalid_params),
                         "not valid JSON"));
    EXPECT_TRUE(contains(err("asset.write_text", {{"path", "assets/data/x.txt"}}, code::invalid_params), "text"));
    EXPECT_FALSE(root.exists("assets/data/bad.json"));
    EXPECT_TRUE(contains(err("asset.read_text", {{"path", "assets/data/none.json"}}, code::not_found), "none.json"));
}

TEST_F(ProjectAuthoring, BuildTakesAGameFolderWhenNoneIsOpen) {
    root.write("games/demo/game.json", quat::test::game_json());
    root.write("games/demo/assets/scenes/main.json", "{}");
    // With a game open, `project` must name it.
    EXPECT_TRUE(contains(err("project.build", {{"project", "games/demo"}}, code::invalid_params), "is open"));
    game.reset();
    const Json r = ok("project.build", {{"project", "games/demo"}});
    ASSERT_EQ(builds.size(), 1U);
    EXPECT_EQ(builds[0].project, root.path() / "games/demo");
    EXPECT_EQ(builds[0].output, root.path() / "games/demo/dist");
    EXPECT_TRUE(contains(r["project"].get<std::string>(), "demo"));
    EXPECT_TRUE(contains(err("project.build", {{"project", "games/none"}}, code::invalid_params), "no game.json"));
    EXPECT_TRUE(contains(err("project.build", {{"project", "../elsewhere"}}, code::invalid_params), "project:"));
    EXPECT_TRUE(contains(err("project.build", Json::object(), code::failed), "pass `project`"));
}

} // namespace

namespace {

// A symlink the writes must not follow; false where the platform refuses to
// create one (Windows without the privilege).
bool plant_symlink(const std::filesystem::path& target, const std::filesystem::path& link, bool directory) {
    std::error_code ec;
    std::filesystem::create_directories(link.parent_path(), ec);
    if (directory) {
        std::filesystem::create_directory_symlink(target, link, ec);
    } else {
        std::filesystem::create_symlink(target, link, ec);
    }
    return !ec;
}

TEST_F(ProjectAuthoring, SymlinksCannotRedirectWrites) {
    root.write("assets/scripts/player.lua", "-- the real script");
    root.write("assets/data/units.json", "{}");
    const auto at = [&](const char* rel) { return root.path() / rel; };
    // The old fixed temp name: a planted link there used to receive the write.
    if (!plant_symlink(at("assets/scripts/player.lua"), at("assets/data/units.json.tmp"), false)) {
        GTEST_SKIP() << "cannot create symlinks here";
    }
    ok("asset.write_text", {{"path", "assets/data/units.json"}, {"text", R"({"hp": 3})"}});
    EXPECT_EQ(root.read("assets/scripts/player.lua"), "-- the real script");
    EXPECT_EQ(root.read("assets/data/units.json"), R"({"hp": 3})");

    // A data file, or a data folder, that is a link to elsewhere in the
    // project: the assets/data/ check runs on the resolved path.
    ASSERT_TRUE(plant_symlink(at("assets/scripts/player.lua"), at("assets/data/evil.json"), false));
    std::string m = err("asset.write_text", {{"path", "assets/data/evil.json"}, {"text", "{}"}}, code::invalid_params);
    EXPECT_TRUE(contains(m, "outside assets/data/")) << m;
    ASSERT_TRUE(plant_symlink(at("assets/scripts"), at("assets/data/linked"), true));
    m = err("asset.write_text", {{"path", "assets/data/linked/x.json"}, {"text", "{}"}}, code::invalid_params);
    EXPECT_TRUE(contains(m, "outside assets/data/")) << m;
    EXPECT_FALSE(std::filesystem::exists(at("assets/scripts/x.json")));
    EXPECT_EQ(root.read("assets/scripts/player.lua"), "-- the real script");
}

TEST_F(ProjectAuthoring, NothingIsWrittenWithoutAnOpenGame) {
    root.write("assets/data/units.json", R"({"hp": 1})");
    game.reset();
    for (const auto& [method, params] : std::vector<std::pair<std::string, Json>>{
             {"asset.write_text", {{"path", "assets/data/units.json"}, {"text", "{}"}}},
             {"input.define", {{"action", {{"name", "dash"}, {"type", "button"}, {"bindings", {"key:q"}}}}}},
             {"input.remove", {{"action", "dash"}}},
             {"project.set", {{"version", "2.0.0"}}}}) {
        const std::string m = err(method, params, code::failed);
        EXPECT_TRUE(contains(m, "no game project is open")) << method << ": " << m;
    }
    EXPECT_EQ(root.read("assets/data/units.json"), R"({"hp": 1})");
    EXPECT_FALSE(std::filesystem::exists(root.path() / "assets/input/actions.json"));
    // Reading still works.
    EXPECT_EQ(ok("asset.read_text", {{"path", "assets/data/units.json"}})["text"], R"({"hp": 1})");
}

} // namespace
