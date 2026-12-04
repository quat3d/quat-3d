// No shader pins its descriptor slots (#212, #435; CLAUDE.md "never hardcode
// descriptor set/binding indices"): every pass builds its set layouts from
// the shader's reflection by resource name, and pipeline creation checks
// each layout against the SPIR-V (pipeline_layout_check_test.cpp). A fixed
// [[vk::binding(n)]] reintroduced in a shader would pin a slot the C++ side
// no longer mirrors; a resource that needs a descriptor set of its own is a
// ParameterBlock (lib/terrain_cdlod_draw.slang).

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <gtest/gtest.h>

namespace {

namespace fs = std::filesystem;

TEST(ShaderSources, DeclareNoFixedBindings) {
    std::size_t scanned = 0;
    for (const auto& entry : fs::recursive_directory_iterator(QUAT_SHADER_SOURCE_DIR)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".slang") continue;
        std::ifstream f(entry.path(), std::ios::binary);
        ASSERT_TRUE(f.good()) << entry.path().generic_string();
        const std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        const std::string name =
            fs::relative(entry.path(), QUAT_SHADER_SOURCE_DIR).generic_string();
        EXPECT_EQ(text.find("vk::binding"), std::string::npos)
            << name << " hard-codes a descriptor binding; declare the resource by name and "
                       "bind it through reflection (rhi::reflected_bindings)";
        ++scanned;
    }
    EXPECT_GT(scanned, 50U) << "no shaders under " << QUAT_SHADER_SOURCE_DIR;
}

} // namespace
