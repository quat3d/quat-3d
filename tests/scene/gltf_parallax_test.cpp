// glTF parallax occlusion extras (R28): the quat_parallax block in a
// material's extras binds a height texture and sets the scale and reference
// plane; a malformed block is ignored with a message (the material draws
// flat), never a load failure.

#include <cstddef>
#include <span>
#include <string>

#include <gtest/gtest.h>

#include "engine/asset/material_parallax.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;
namespace a = engine::asset;

std::span<const std::byte> bytes(const std::string& text) {
    return {reinterpret_cast<const std::byte*>(text.data()), text.size()};
}

// Images as data URIs (bytes only: material extraction does not decode them).
constexpr const char* k_png = "data:image/png;base64,AAAA";

std::string gltf(const std::string& extras) {
    return std::string(R"({"asset":{"version":"2.0"},)") +
           R"("images":[{"uri":")" + k_png + R"("},{"uri":")" + k_png + R"("}],)" +
           R"("textures":[{"source":0},{"source":1}],)" +
           R"("materials":[{"normalTexture":{"index":0},"extras":)" + extras + R"(}, {}]})";
}

TEST(GltfParallax, ExtrasBindTheHeightTexture) {
    auto mats = s::GltfLoader::load_material_data_from_memory(
        bytes(gltf(R"({"quat_parallax":{"height_texture":{"index":1},"scale":0.02,"reference":0.5}})")),
        ".");
    ASSERT_OK(mats);
    ASSERT_EQ(mats->size(), 2U);
    const s::MaterialData& m = (*mats)[0];
    EXPECT_EQ(m.height_image, 1U);
    EXPECT_NE(m.params.flags & a::material_has_height, 0U);
    EXPECT_FLOAT_EQ(m.params.parallax.x, 0.02F);
    EXPECT_FLOAT_EQ(m.params.parallax.y, 0.5F);
    EXPECT_TRUE(a::material_has_relief(m.params));
    // Materials without the block are untouched.
    EXPECT_EQ((*mats)[1].height_image, s::no_texture);
    EXPECT_FALSE(a::material_has_relief((*mats)[1].params));
}

TEST(GltfParallax, MalformedExtrasLeaveTheMaterialFlat) {
    for (const char* extras :
         {R"({"quat_parallax":{"height_texture":{"index":7},"scale":0.02}})",
          R"({"quat_parallax":{"height_texture":{"index":1},"scale":9}})",
          R"({"quat_parallax":"yes"})"}) {
        auto mats = s::GltfLoader::load_material_data_from_memory(bytes(gltf(extras)), ".");
        ASSERT_OK(mats);
        const s::MaterialData& m = (*mats)[0];
        EXPECT_EQ(m.height_image, s::no_texture) << extras;
        EXPECT_EQ(m.params.flags & a::material_has_height, 0U) << extras;
        EXPECT_FALSE(a::material_has_relief(m.params)) << extras;
    }
}

} // namespace
