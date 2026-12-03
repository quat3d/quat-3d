// Parallax occlusion material data (R28): the glTF extras block, read as
// untrusted JSON through engine/core/json_fields.hpp, and what it sets.

#include <string>

#include <gtest/gtest.h>

#include "engine/asset/material_parallax.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace a = engine::asset;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

TEST(MaterialParallax, ReadsAValidBlock) {
    auto r = a::read_parallax_extras(
        R"({"other": 1, "quat_parallax": {"height_texture": {"index": 2}, "scale": 0.01,
             "reference": 0.25}})",
        3);
    ASSERT_OK(r);
    ASSERT_TRUE(r->has_value());
    EXPECT_EQ((*r)->height_texture, 2U);
    EXPECT_FLOAT_EQ((*r)->scale, 0.01F);
    EXPECT_FLOAT_EQ((*r)->reference, 0.25F);

    a::PbrMaterialParams p;
    a::apply_parallax(**r, true, p);
    EXPECT_NE(p.flags & a::material_has_height, 0U);
    EXPECT_FLOAT_EQ(a::material_height_scale(p), 0.01F);
    EXPECT_FLOAT_EQ(a::material_height_reference(p), 0.25F);
    EXPECT_TRUE(a::material_has_relief(p));
    // No image behind the texture: no flag, no relief.
    a::apply_parallax(**r, false, p);
    EXPECT_EQ(p.flags & a::material_has_height, 0U);
    EXPECT_FALSE(a::material_has_relief(p));
}

TEST(MaterialParallax, AbsentBlockIsNotAnError) {
    for (const char* text : {"", R"({})", R"({"quat_seasonal": {}})"}) {
        auto r = a::read_parallax_extras(text, 4);
        ASSERT_OK(r);
        EXPECT_FALSE(r->has_value()) << text;
    }
    // A scale of 0 is valid: relief off.
    auto r = a::read_parallax_extras(R"({"quat_parallax": {"height_texture": {"index": 0},
                                         "scale": 0}})",
                                     1);
    ASSERT_OK(r);
    a::PbrMaterialParams p;
    a::apply_parallax(**r, true, p);
    EXPECT_FALSE(a::material_has_relief(p));
}

TEST(MaterialParallax, RejectsMalformedBlocksNamingTheField) {
    struct Case {
        const char* text;
        const char* message;
    };
    const Case cases[] = {
        {"not json", "not a JSON object"},
        {"[1, 2]", "not a JSON object"},
        {R"({"quat_parallax": 3})", "extras.quat_parallax: expected an object"},
        {R"({"quat_parallax": {"scale": 0.01}})", "extras.quat_parallax.height_texture: missing"},
        {R"({"quat_parallax": {"height_texture": {"index": 9}, "scale": 0.01}})",
         "extras.quat_parallax.height_texture.index: expected an integer in [0, 3]"},
        {R"({"quat_parallax": {"height_texture": {"index": -1}, "scale": 0.01}})",
         "height_texture.index: expected an integer"},
        {R"({"quat_parallax": {"height_texture": {"index": 1.5}, "scale": 0.01}})",
         "height_texture.index: expected an integer"},
        {R"({"quat_parallax": {"height_texture": {}, "scale": 0.01}})",
         "height_texture.index: missing"},
        {R"({"quat_parallax": {"height_texture": {"index": 0, "texCoord": 1}, "scale": 0.01}})",
         "height_texture.texCoord: expected an integer in [0, 0]"},
        {R"({"quat_parallax": {"height_texture": {"index": 0}}})", "extras.quat_parallax.scale: missing"},
        {R"({"quat_parallax": {"height_texture": {"index": 0}, "scale": 0.3}})",
         "extras.quat_parallax.scale: expected a number in [0, 0.25]"},
        {R"({"quat_parallax": {"height_texture": {"index": 0}, "scale": "deep"}})",
         "extras.quat_parallax.scale"},
        {R"({"quat_parallax": {"height_texture": {"index": 0}, "scale": 0.01, "reference": 2}})",
         "extras.quat_parallax.reference: expected a number in [0, 1]"},
        {R"({"quat_parallax": {"height_texture": {"index": 0}, "scale": 0.01, "depth": 1}})",
         "extras.quat_parallax.depth: unknown field"},
    };
    for (const Case& c : cases) {
        auto r = a::read_parallax_extras(c.text, 4);
        ASSERT_FALSE(r) << c.text;
        EXPECT_TRUE(contains(r.error().message, c.message))
            << c.text << "\n  got: " << r.error().message;
    }
    // A file without textures cannot name one.
    auto r = a::read_parallax_extras(
        R"({"quat_parallax": {"height_texture": {"index": 0}, "scale": 0.01}})", 0);
    ASSERT_FALSE(r);
    EXPECT_TRUE(contains(r.error().message, "no textures")) << r.error().message;
}

} // namespace
