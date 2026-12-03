// save_scene into a project (#385): with a project root, the scene file is
// replaced through core::write_confined, so a directory swapped for a symlink
// out of the project, before or while the path is walked, cannot redirect
// the write.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#include <gtest/gtest.h>

#include "engine/core/confined_file.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_io.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace s = engine::scene;

[[nodiscard]] std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct SwapDir {
    fs::path dir;
    fs::path target;
    bool     done = false;
};

void swap_dir(void* user, std::size_t step) {
    auto& sw = *static_cast<SwapDir*>(user);
    if (sw.done || step != 0) return;
    sw.done = true;
    std::error_code ec;
    fs::rename(sw.dir, fs::path(sw.dir) += "_old", ec);
    if (!ec) fs::create_directory_symlink(sw.target, sw.dir, ec);
}

TEST(SceneSaveConfine, WritesInsideTheProject) {
    quat::test::TempDir project{"scene-save"};
    s::Scene scene;
    (void)scene.create_entity("crate");
    const fs::path file = project.path() / "scenes" / "level.json";
    ASSERT_OK(s::save_scene(scene, file, nullptr, nullptr, project.path()));
    EXPECT_NE(slurp(file).find("crate"), std::string::npos);
}

TEST(SceneSaveConfine, DirectorySwappedForALinkIsNotWrittenThrough) {
    quat::test::TempDir project{"scene-save-race"};
    quat::test::TempDir outside{"scene-save-out"};
    fs::create_directories(project.path() / "scenes");
    std::ofstream(outside.path() / "level.json") << "untouched";
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "probe", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    fs::remove(project.path() / "probe");

    s::Scene scene;
    (void)scene.create_entity("crate");
    SwapDir swap{project.path() / "scenes", outside.path()};
    engine::core::detail::set_confine_step_hook(&swap_dir, &swap);
    auto saved =
        s::save_scene(scene, project.path() / "scenes" / "level.json", nullptr, nullptr, project.path());
    engine::core::detail::set_confine_step_hook(nullptr, nullptr);
    ASSERT_TRUE(swap.done);
    EXPECT_ERR(saved);
    EXPECT_EQ(slurp(outside.path() / "level.json"), "untouched");
}

// The review's scenario: `scenes` is swapped for a link out *before*
// save_scene runs (after the remote handler's check). The file is spelled
// inside the project, so only the confined walk may write it: an error, and
// nothing outside changes.
TEST(SceneSaveConfine, FolderLinkedOutBeforeTheCallIsRefused) {
    quat::test::TempDir project{"scene-save-before"};
    quat::test::TempDir outside{"scene-save-before-out"};
    std::ofstream(outside.path() / "level.json") << "untouched";
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "scenes", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    s::Scene scene;
    (void)scene.create_entity("crate");
    EXPECT_ERR(s::save_scene(scene, project.path() / "scenes" / "level.json", nullptr, nullptr,
                             project.path()));
    EXPECT_EQ(slurp(outside.path() / "level.json"), "untouched");
}

} // namespace
