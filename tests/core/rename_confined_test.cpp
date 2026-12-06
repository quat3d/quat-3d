// core::rename_confined: moves a file inside the root without a check-then-use
// race, creating folders above the target, refusing to clobber unless asked.

#include <filesystem>
#include <string>

#include <gtest/gtest.h>

#include "engine/core/confined_file.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::core::ConfinedError;
using engine::core::rename_confined;
using Kind = ConfinedError::Kind;

TEST(RenameConfined, MovesAFileAndCreatesTheTargetFolder) {
    quat::test::TempProject p("quat_rename");
    p.write("assets/a.png", "bytes");
    ASSERT_TRUE(rename_confined(p.path(), "assets/a.png", "assets/new/dir/b.png").has_value());
    EXPECT_FALSE(p.exists("assets/a.png"));
    EXPECT_EQ(p.read("assets/new/dir/b.png"), "bytes");
}

TEST(RenameConfined, RefusesToReplaceUnlessAsked) {
    quat::test::TempProject p("quat_rename_clobber");
    p.write("a.txt", "A");
    p.write("b.txt", "B");
    auto refused = rename_confined(p.path(), "a.txt", "b.txt");
    ASSERT_FALSE(refused.has_value());
    EXPECT_NE(refused.error().message.find("already exists"), std::string::npos) << refused.error().message;
    EXPECT_EQ(p.read("a.txt"), "A");
    EXPECT_EQ(p.read("b.txt"), "B");
    ASSERT_TRUE(rename_confined(p.path(), "a.txt", "b.txt", /*replace=*/true).has_value());
    EXPECT_FALSE(p.exists("a.txt"));
    EXPECT_EQ(p.read("b.txt"), "A");
}

TEST(RenameConfined, RefusesMissingDirectoriesAndEscapes) {
    quat::test::TempProject p("quat_rename_bad");
    p.write("a.txt", "A");
    fs::create_directories(p.path() / "dir");
    EXPECT_EQ(rename_confined(p.path(), "nope.txt", "x.txt").error().kind, Kind::not_found);
    EXPECT_EQ(rename_confined(p.path(), "dir", "dir2").error().kind, Kind::not_regular) << "directories are not moved";
    p.write("c.txt", "C");
    EXPECT_EQ(rename_confined(p.path(), "c.txt", "dir", true).error().kind, Kind::not_regular);
    EXPECT_EQ(rename_confined(p.path(), "a.txt", "../out.txt").error().kind, Kind::escapes);
    EXPECT_EQ(rename_confined(p.path(), "../a.txt", "b.txt").error().kind, Kind::escapes);
    EXPECT_EQ(rename_confined(p.path(), "", "b.txt").error().kind, Kind::invalid);
    EXPECT_TRUE(p.exists("a.txt"));
}

TEST(RenameConfined, MovesALinkItselfNeverItsTarget) {
    quat::test::TempProject p("quat_rename_link");
    p.write("target.txt", "T");
    std::error_code ec;
    fs::create_symlink("target.txt", p.path() / "link.txt", ec);
    if (ec) GTEST_SKIP() << "cannot create symlinks here: " << ec.message();
    ASSERT_TRUE(rename_confined(p.path(), "link.txt", "moved.txt").has_value());
    EXPECT_TRUE(fs::is_symlink(p.path() / "moved.txt"));
    EXPECT_EQ(p.read("target.txt"), "T");
    EXPECT_FALSE(p.exists("link.txt"));
}

} // namespace
