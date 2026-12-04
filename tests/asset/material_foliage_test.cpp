// Foliage materials (R14.2): the glTF `quat_foliage` extras block, the
// wind settings it carries, and the material override fields that tune it.

#include <string>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/asset/material_foliage.hpp"
#include "engine/scene/material_override.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace asset = engine::asset;
namespace s = engine::scene;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

} // namespace

TEST(MaterialFoliageExtras, ReadsTheAuthoredBlock) {
    asset::PbrMaterialParams p;
    const auto r = asset::apply_foliage_extras(
        R"({"quat_foliage": {"transmission": 0.4, "scatter": 0.6, "wrap": 0.25, "flutter": 0.03,
            "flutter_hz": 1.8, "canopy_extinction": 0.6,
            "wind": {"bend": 0.05, "branch": 0.1, "sway": 0.3, "frequency_hz": 0.5}}})",
        p);
    ASSERT_OK(r);
    EXPECT_TRUE(*r);
    EXPECT_TRUE(asset::material_is_foliage(p));
    EXPECT_FLOAT_EQ(p.diffuse_transmission, 0.4F);
    EXPECT_EQ(p.foliage, glm::vec4(0.6F, 0.25F, 0.03F, 1.8F));
    EXPECT_EQ(p.foliage_wind, glm::vec4(0.05F, 0.1F, 0.3F, 0.5F));
    EXPECT_FLOAT_EQ(p.foliage_canopy.x, 0.6F);
    const engine::renderer::FoliageWindSettings w = asset::foliage_wind_settings(p);
    EXPECT_FLOAT_EQ(w.bend, 0.05F);
    EXPECT_FLOAT_EQ(w.branch, 0.1F);
    EXPECT_FLOAT_EQ(w.flutter, 0.03F);
    EXPECT_FLOAT_EQ(w.flutter_hz, 1.8F);
    EXPECT_FLOAT_EQ(w.frequency_hz, 0.5F);
}

TEST(MaterialFoliageExtras, AnEmptyBlockIsAStillDefaultLeaf) {
    asset::PbrMaterialParams p;
    p.diffuse_transmission = 0.2F; // KHR_materials_diffuse_transmission's, kept
    const auto r = asset::apply_foliage_extras(R"({"quat_foliage": {}})", p);
    ASSERT_OK(r);
    EXPECT_TRUE(asset::material_is_foliage(p));
    EXPECT_FLOAT_EQ(p.diffuse_transmission, 0.2F);
    EXPECT_FLOAT_EQ(p.foliage.x, asset::k_default_foliage_scatter);
    EXPECT_FLOAT_EQ(p.foliage.y, asset::k_default_foliage_wrap);
    EXPECT_FLOAT_EQ(p.foliage_canopy.x, 0.0F); // a thin leaf
    EXPECT_FALSE(asset::foliage_wind_settings(p).moves());
}

TEST(MaterialFoliageExtras, NoBlockIsNotFoliage) {
    asset::PbrMaterialParams p;
    for (const char* text : {"", R"({})", R"({"quat_seasonal": {}})"}) {
        const auto r = asset::apply_foliage_extras(text, p);
        ASSERT_OK(r);
        EXPECT_FALSE(*r);
    }
    EXPECT_FALSE(asset::material_is_foliage(p));
    EXPECT_FALSE(asset::foliage_wind_settings(p).moves());
}

TEST(MaterialFoliageExtras, MalformedBlocksChangeNothing) {
    const struct {
        const char* text;
        const char* names;
    } cases[] = {
        {R"({"quat_foliage": 3})", "expected an object"},
        {R"({"quat_foliage": {"scatter": 1.2}})", "scatter"},
        {R"({"quat_foliage": {"wrap": -1}})", "wrap"},
        {R"({"quat_foliage": {"canopy_extinction": 50}})", "canopy_extinction"},
        {R"({"quat_foliage": {"wind": {"bend": "lots"}}})", "wind.bend"},
        {R"({"quat_foliage": {"wind": {"frequency_hz": 0}}})", "frequency_hz"},
        {R"({"quat_foliage": {"leaves": 1}})", "leaves"},
        {R"(not json)", "not a JSON object"},
    };
    for (const auto& c : cases) {
        asset::PbrMaterialParams p;
        const asset::PbrMaterialParams before = p;
        const auto r = asset::apply_foliage_extras(c.text, p);
        ASSERT_FALSE(r) << c.text;
        EXPECT_TRUE(contains(r.error().message, c.names)) << r.error().message;
        EXPECT_EQ(p.flags, before.flags);
        EXPECT_EQ(p.foliage, before.foliage);
    }
}

// The override fields reach every foliage parameter; `foliage` toggles the
// shading model, giving a standard material the default lobe.
TEST(MaterialFoliageOverride, FieldsReachTheParameters) {
    asset::PbrMaterialParams p;
    const s::MaterialFieldInfo* on = s::find_material_field("foliage");
    ASSERT_NE(on, nullptr);
    s::set_material_field_value(p, *on, glm::vec4(1.0F));
    EXPECT_TRUE(asset::material_is_foliage(p));
    EXPECT_FLOAT_EQ(p.foliage.x, asset::k_default_foliage_scatter);
    const struct {
        const char* name;
        float       value;
        const float* field;
    } fields[] = {
        {"foliage_scatter", 0.7F, &p.foliage.x}, {"foliage_wrap", 0.2F, &p.foliage.y},
        {"leaf_flutter", 0.05F, &p.foliage.z},    {"leaf_flutter_hz", 2.5F, &p.foliage.w},
        {"wind_bend", 0.08F, &p.foliage_wind.x},  {"wind_branch", 0.3F, &p.foliage_wind.y},
        {"wind_sway", 0.6F, &p.foliage_wind.z},   {"wind_frequency", 0.9F, &p.foliage_wind.w},
        {"canopy_extinction", 0.7F, &p.foliage_canopy.x},
    };
    for (const auto& f : fields) {
        const s::MaterialFieldInfo* info = s::find_material_field(f.name);
        ASSERT_NE(info, nullptr) << f.name;
        s::set_material_field_value(p, *info, glm::vec4(f.value));
        EXPECT_FLOAT_EQ(*f.field, f.value) << f.name;
        EXPECT_FLOAT_EQ(s::material_field_value(p, *info).x, f.value) << f.name;
    }
    // Out of range is clamped into the field's range.
    s::set_material_field_value(p, *s::find_material_field("foliage_scatter"), glm::vec4(5.0F));
    EXPECT_FLOAT_EQ(p.foliage.x, asset::k_max_foliage_scatter);
    s::set_material_field_value(p, *on, glm::vec4(0.0F));
    EXPECT_FALSE(asset::material_is_foliage(p));
    EXPECT_FLOAT_EQ(s::material_field_value(p, *on).x, 0.0F);
}
