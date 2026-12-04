// Path confinement shared by game.json, scene references and remote
// requests (core::confine_to_root, core::relative_inside).

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

#include <gtest/gtest.h>

#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::core::confine_to_root;
using engine::core::relative_inside;
using engine::core::resolve_project_path;

TEST(PathConfine, ConfinesRelativePaths) {
    quat::test::TempProject root("quat_confine");
    auto ok = confine_to_root(root.path(), "a/./b/../c.json");
    ASSERT_OK(ok);
    EXPECT_EQ(*ok, root.path() / "a" / "c.json");
    EXPECT_ERR(confine_to_root(root.path(), ""));
    EXPECT_ERR(confine_to_root(root.path(), "."));
    EXPECT_ERR(confine_to_root(root.path(), "../x"));
    EXPECT_ERR(confine_to_root(root.path(), "/abs"));
}

TEST(PathConfine, ResolvesProjectRelativePaths) {
    quat::test::TempProject root("quat_resolve");
    auto ok = resolve_project_path(root.path(), "assets/./meshes/../meshes/a.glb");
    ASSERT_OK(ok);
    EXPECT_EQ(ok->absolute, root.path() / "assets" / "meshes" / "a.glb");
    EXPECT_EQ(ok->relative, fs::path("assets") / "meshes" / "a.glb");
    EXPECT_FALSE(ok->was_absolute);
    EXPECT_ERR(resolve_project_path(root.path(), ""));
    EXPECT_ERR(resolve_project_path(root.path(), "."));
    EXPECT_ERR(resolve_project_path(root.path(), std::string_view("a\0b", 3)));
    auto up = resolve_project_path(root.path(), "assets/../../x.glb");
    ASSERT_FALSE(up.has_value());
    EXPECT_NE(up.error().message.find("escapes the project root"), std::string::npos);
}

TEST(PathConfine, AbsolutePathsMustLieInsideTheRoot) {
    quat::test::TempProject root("quat_resolve_abs");
    quat::test::TempProject other("quat_resolve_other");
    const fs::path inside = root.path() / "assets" / "a.glb";
    auto ok = resolve_project_path(root.path(), engine::core::path_to_utf8(inside));
    ASSERT_OK(ok);
    EXPECT_TRUE(ok->was_absolute);
    EXPECT_EQ(ok->relative, fs::path("assets") / "a.glb");
    EXPECT_EQ(ok->absolute, root.path() / "assets" / "a.glb");

    auto out = resolve_project_path(root.path(), engine::core::path_to_utf8(other.path() / "a.glb"));
    ASSERT_FALSE(out.has_value());
    EXPECT_NE(out.error().message.find("outside the project root"), std::string::npos);
    // A sibling whose name starts with the root's is not inside it.
    fs::path sibling = root.path();
    sibling += "x";
    sibling /= "a.glb";
    EXPECT_ERR(resolve_project_path(root.path(), engine::core::path_to_utf8(sibling)));
    // Climbing out of the root through an absolute spelling.
    EXPECT_ERR(resolve_project_path(root.path(),
                                    engine::core::path_to_utf8(root.path() / ".." / "x.glb")));
}

TEST(PathConfine, SymlinkEscapesAreRefused) {
    quat::test::TempProject root("quat_resolve_link");
    quat::test::TempProject other("quat_resolve_target");
    other.write("secret.glb", "x");
    root.write("assets/real.glb", "x");
    std::error_code ec;
    fs::create_directory_symlink(other.path(), root.path() / "assets" / "out", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    EXPECT_ERR(resolve_project_path(root.path(), "assets/out/secret.glb"));
    EXPECT_ERR(resolve_project_path(
        root.path(), engine::core::path_to_utf8(root.path() / "assets" / "out" / "secret.glb")));

    // A root reached through a symlink still accepts absolute paths written
    // with its resolved spelling, and the other way round.
    quat::test::TempProject links("quat_resolve_alias");
    fs::create_directory_symlink(root.path(), links.path() / "alias", ec);
    ASSERT_FALSE(ec) << ec.message();
    auto via_alias = resolve_project_path(
        links.path() / "alias", engine::core::path_to_utf8(root.path() / "assets" / "real.glb"));
    ASSERT_OK(via_alias);
    EXPECT_EQ(via_alias->relative, fs::path("assets") / "real.glb");
    auto via_real = resolve_project_path(
        root.path(), engine::core::path_to_utf8(links.path() / "alias" / "assets" / "real.glb"));
    ASSERT_OK(via_real);
    EXPECT_EQ(via_real->relative, fs::path("assets") / "real.glb");
}

TEST(PathConfine, RootIfInside) {
    quat::test::TempProject root("quat_root_if");
    quat::test::TempProject other("quat_root_if_other");
    EXPECT_EQ(engine::core::root_if_inside(root.path(), root.path() / "models" / "a.gltf"),
              root.path());
    EXPECT_TRUE(engine::core::root_if_inside(root.path(), other.path() / "a.gltf").empty());
    EXPECT_TRUE(engine::core::root_if_inside(root.path(), root.path() / ".." / "a.gltf").empty());
    EXPECT_TRUE(engine::core::root_if_inside({}, root.path() / "a.gltf").empty());
}

TEST(PathConfine, RelativeInside) {
    const fs::path root = fs::absolute("project");
    EXPECT_EQ(relative_inside(root, root / "assets" / "a.glb"), fs::path("assets") / "a.glb");
    EXPECT_EQ(relative_inside(root, root / "assets" / ".." / "b.json"), fs::path("b.json"));
    EXPECT_TRUE(relative_inside(root, root).empty());
    EXPECT_TRUE(relative_inside(root, root / ".." / "elsewhere").empty());
    EXPECT_TRUE(relative_inside(root, fs::absolute("projectile") / "x").empty());
}

TEST(PathConfine, FindsAFileInTheProjectThenInTheFallbackRoot) {
    quat::test::TempProject project("quat_find_project");
    quat::test::TempProject engine("quat_find_engine");
    project.write("assets/mine.png", "p");
    engine.write("assets/builtin.png", "e");
    engine.write("assets/mine.png", "shadowed");

    auto own = engine::core::find_file_in_roots(project.path(), engine.path(), "assets/mine.png");
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(own->root, project.path()) << "the project's file wins";
    EXPECT_EQ(own->file, project.path() / "assets" / "mine.png");

    auto builtin = engine::core::find_file_in_roots(project.path(), engine.path(), "assets/builtin.png");
    ASSERT_TRUE(builtin.has_value());
    EXPECT_EQ(builtin->root, engine.path()) << "a built-in asset the project lacks";

    EXPECT_FALSE(engine::core::find_file_in_roots(project.path(), engine.path(), "assets/none.png").has_value());
    EXPECT_FALSE(engine::core::find_file_in_roots(project.path(), {}, "assets/builtin.png").has_value())
        << "without a fallback root the built-in file is not found";
}

TEST(PathConfine, AnInvalidPathIsRefusedWhateverTheFallbackHolds) {
    quat::test::TempProject project("quat_find_project");
    quat::test::TempProject engine("quat_find_engine");
    engine.write("assets/builtin.png", "e");
    for (const char* bad : {"", "../x.png", "/etc/passwd", "assets/../../escape.png"}) {
        EXPECT_FALSE(engine::core::find_file_in_roots(project.path(), engine.path(), bad).has_value()) << bad;
    }
}

TEST(PathConfine, FindFileErrorsSayWhetherThePathOrTheFileIsWrong) {
    using engine::core::FindFileError;
    quat::test::TempProject project("quat_find_project");
    quat::test::TempProject engine("quat_find_engine");
    project.write("assets/mine.png", "p");
    const auto kind_of = [&](std::string_view path) {
        auto r = engine::core::find_file_in_roots(project.path(), engine.path(), path);
        EXPECT_FALSE(r.has_value()) << path;
        return r ? FindFileError::Kind::not_found : r.error().kind;
    };
    EXPECT_EQ(kind_of("assets/none.png"), FindFileError::Kind::not_found);
    EXPECT_EQ(kind_of("../x.png"), FindFileError::Kind::invalid_path);
    EXPECT_EQ(kind_of(""), FindFileError::Kind::invalid_path);
    // ':' in any component: an NTFS alternate data stream or a drive, which
    // no OS takes as a portable file name.
    EXPECT_EQ(kind_of("assets/mine.png:stream"), FindFileError::Kind::invalid_path);
    EXPECT_EQ(kind_of("assets/a:b/mine.png"), FindFileError::Kind::invalid_path);
    EXPECT_EQ(kind_of("C:mine.png"), FindFileError::Kind::invalid_path);
}

TEST(PathConfine, FindFileRefusesAnEmptyProjectRootInsteadOfReadingTheWorkingDirectory) {
    quat::test::TempProject engine("quat_find_engine");
    engine.write("assets/builtin.png", "e");
    auto r = engine::core::find_file_in_roots({}, engine.path(), "assets/builtin.png");
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().kind, engine::core::FindFileError::Kind::invalid_path);
}

TEST(PathConfine, FindFileDoesNotFollowProjectSymlinksOutOfTheProject) {
    quat::test::TempProject project("quat_find_project");
    quat::test::TempProject engine("quat_find_engine");
    quat::test::TempProject elsewhere("quat_find_elsewhere");
    engine.write("assets/builtin.png", "e");
    elsewhere.write("secret.png", "s");
    std::error_code ec;
    fs::create_directory_symlink(elsewhere.path(), project.path() / "link", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::create_directory_symlink(engine.path() / "assets", project.path() / "into_engine", ec);
    // A symlink to a directory outside the project, and one into the engine
    // root: neither is the project's file, whatever it points at.
    for (const char* path : {"link/secret.png", "into_engine/builtin.png"}) {
        auto r = engine::core::find_file_in_roots(project.path(), engine.path(), path);
        ASSERT_FALSE(r.has_value()) << path;
        EXPECT_EQ(r.error().kind, engine::core::FindFileError::Kind::invalid_path) << path;
    }
}

} // namespace
