// Script reads are confined (#385, #434): script::read_script walks
// <project>/assets/scripts as a base reached without following links, so a
// scripts folder swapped for a link out of the project is refused rather
// than read (and run by Lua).

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include <gtest/gtest.h>

#include "engine/script/script_source.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;

TEST(ScriptSourceConfine, ReadsScriptsInsideTheProject) {
    quat::test::TempDir project{"script-confine"};
    fs::create_directories(project.path() / "assets" / "scripts" / "game");
    std::ofstream(project.path() / "assets" / "scripts" / "game" / "coin.lua") << "return {}";
    auto source = engine::script::read_script(project.path() / "assets" / "scripts", "game/coin.lua");
    ASSERT_TRUE(source.has_value()) << source.error().message;
    EXPECT_EQ(*source, "return {}");
}

TEST(ScriptSourceConfine, ScriptsFolderLinkedOutIsRefused) {
    quat::test::TempDir project{"script-confine-link"};
    quat::test::TempDir outside{"script-confine-out"};
    std::ofstream(outside.path() / "evil.lua") << "os.exit()";
    fs::create_directories(project.path() / "assets");
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "assets" / "scripts", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    auto source = engine::script::read_script(project.path() / "assets" / "scripts", "evil.lua");
    EXPECT_FALSE(source.has_value()) << "read a script through a scripts folder linked out";
}

} // namespace
