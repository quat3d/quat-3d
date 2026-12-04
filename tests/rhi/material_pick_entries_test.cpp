// An authored material's GBuffer program keeps the pick twins of its entry
// points (vertex_pick / pick_main, lib/material_pass_gbuffer.slang): render.pick
// draws it with them, so a material program that loses one must be refused
// like one that loses vertex_main (#577).

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <gtest/gtest.h>

#include "engine/rhi/material_shader_names.hpp"
#include "engine/rhi/shader_reflection.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace rhi = engine::rhi;
namespace fs = std::filesystem;

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

TEST(MaterialPickEntries, TheRequiredEntriesNameThePickTwins) {
    const auto entries = rhi::material_shaders::required_entries();
    for (const char* name : {"vertex_main", "fragment_main", "vertex_pick", "pick_main"}) {
        EXPECT_NE(std::find(entries.begin(), entries.end(), name), entries.end()) << name;
    }
}

// The cooked lava material (assets/shaders/materials/lava.slang) fits the
// built-in GBuffer program, pick entries included. A tree with cooked shaders
// has it: the shader target cooks every material, so a missing file is a
// build problem and fails rather than skips.
TEST(MaterialPickEntries, CookedMaterialKeepsEveryRequiredEntry) {
    const fs::path dir = QUAT_COOKED_SHADER_DIR;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) GTEST_SKIP() << "no cooked shaders at " << dir;
    const fs::path builtin = dir / "gbuffer.json";
    const fs::path lava = dir / "materials" / "lava.gbuffer.json";
    ASSERT_TRUE(fs::is_regular_file(builtin, ec)) << "missing " << builtin;
    ASSERT_TRUE(fs::is_regular_file(lava, ec)) << "missing " << lava;
    const auto base = rhi::parse_reflection_json(read_file(builtin));
    const auto mine = rhi::parse_reflection_json(read_file(lava));
    ASSERT_OK(base);
    ASSERT_OK(mine);
    const auto entries = rhi::material_shaders::required_entries();
    EXPECT_OK(rhi::check_reflection_compatible(*base, *mine, entries));

    // The same program without its pick twins is refused, naming the entry.
    rhi::ShaderReflection no_pick = *mine;
    std::erase_if(no_pick.entry_points, [](const rhi::EntryPoint& e) {
        return e.name == "vertex_pick" || e.name == "pick_main";
    });
    const auto refused = rhi::check_reflection_compatible(*base, no_pick, entries);
    ASSERT_ERR(refused);
    EXPECT_NE(refused.error().message.find("vertex_pick"), std::string::npos)
        << refused.error().message;
}

} // namespace
