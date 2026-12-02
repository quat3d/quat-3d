// The IBL bake's descriptor layouts come from shader reflection (#212): its
// four shaders declare their resources by name only, and the bakers
// (IblBaker, DynamicIbl) look every binding up through ibl_kernels.cpp. A
// fixed [[vk::binding(n)]] reintroduced in a shader would silently pin a
// slot the C++ side no longer mirrors by hand; the GPU tests in ibl_test.cpp
// check that the reflected layouts bake correct maps.

#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

namespace {

TEST(IblShaders, DeclareNoFixedBindings) {
    for (const char* name : {"ibl_bake_env", "ibl_irradiance", "ibl_prefilter", "ibl_brdf_lut"}) {
        std::ifstream f(std::string(QUAT_SHADER_SOURCE_DIR) + "/" + name + ".slang");
        ASSERT_TRUE(f.good()) << name;
        std::stringstream text;
        text << f.rdbuf();
        EXPECT_EQ(text.str().find("vk::binding"), std::string::npos)
            << name << ".slang hard-codes a binding; the bake reflects them (ibl_kernels.cpp)";
    }
}

} // namespace
