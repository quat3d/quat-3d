// Material tuning (A8): the field table, the `material` override codec, where
// edits land (Primitive vs. MaterialOverride) and which material is drawn.
// Device-free: materials come from AssetManager loaders without GPU buffers.

#include <set>
#include <string>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/material_override.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;
namespace asset = engine::asset;
using nlohmann::json;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

const s::MaterialFieldInfo& field(std::string_view name) {
    const s::MaterialFieldInfo* f = s::find_material_field(name);
    EXPECT_NE(f, nullptr) << name;
    return *f;
}

asset::AssetHandle<asset::MaterialAsset> cpu_material(asset::AssetManager& assets,
                                                      const std::string& key,
                                                      const asset::PbrMaterialParams& params) {
    return assets.load<asset::MaterialAsset>(key, [&](const std::filesystem::path&) {
        asset::MaterialAsset m;
        m.params = params;
        return std::expected<asset::MaterialAsset, engine::core::Error>(std::move(m));
    });
}

TEST(MaterialOverride, FieldTableIsConsistent) {
    std::set<std::string> names;
    std::uint32_t bits = 0;
    for (const s::MaterialFieldInfo& f : s::material_fields()) {
        EXPECT_TRUE(names.insert(std::string(f.name)).second) << f.name;
        EXPECT_EQ(bits & f.bit, 0U) << f.name << " shares a bit";
        bits |= f.bit;
        EXPECT_LT(f.min, f.max) << f.name;
        EXPECT_FALSE(f.hint.empty()) << f.name;
        // Each field reads back what it stores (clamped).
        asset::PbrMaterialParams p;
        const glm::vec4 v(f.max, f.min, f.max, f.min);
        s::set_material_field_value(p, f, v);
        const glm::vec4 back = s::material_field_value(p, f);
        EXPECT_FLOAT_EQ(back.x, f.kind == s::MaterialFieldKind::color4 ? 1.0F : f.max) << f.name;
    }
    EXPECT_EQ(s::material_fields_schema().size(), s::material_fields().size());
}

TEST(MaterialOverride, TransmissionTogglesTheGlassFlag) {
    asset::PbrMaterialParams p;
    s::set_material_field_value(p, field("transmission"), glm::vec4(0.8F));
    EXPECT_NE(p.flags & asset::material_transmission, 0U);
    s::set_material_field_value(p, field("transmission"), glm::vec4(0.0F));
    EXPECT_EQ(p.flags & asset::material_transmission, 0U);
}

TEST(MaterialOverride, CodecMergesClearsAndRejects) {
    s::MaterialOverride o;
    ASSERT_OK(s::decode_material_override(
        json{{"roughness", 0.2}, {"base_color", "#ff0000"}, {"emissive_nits", {8000, 0, 0}}}, o,
        true));
    EXPECT_EQ(o.mask,
              field("roughness").bit | field("base_color").bit | field("emissive_nits").bit);
    EXPECT_FLOAT_EQ(o.values.roughness_factor, 0.2F);
    EXPECT_FLOAT_EQ(o.values.base_color_factor.r, 1.0F);
    // cd/m² in, HDR units (16 000 cd/m² each) in the material.
    EXPECT_FLOAT_EQ(o.values.emissive_factor.x, 0.5F);

    // null drops one override, absent fields stay.
    ASSERT_OK(s::decode_material_override(json{{"roughness", nullptr}}, o, true));
    EXPECT_EQ(o.mask, field("base_color").bit | field("emissive_nits").bit);
    const json enc = s::encode_material_override(o);
    EXPECT_EQ(enc.size(), 2U);
    EXPECT_EQ(enc["emissive_nits"], json({8000.0, 0.0, 0.0}));

    // Errors name the field and change nothing.
    const std::uint32_t before = o.mask;
    auto e = s::decode_material_override(json{{"metallic", 0.5}, {"roughness", 2}}, o, true);
    ASSERT_FALSE(e);
    EXPECT_TRUE(contains(e.error().message, "material.roughness: expected a number in [0, 1]"))
        << e.error().message;
    EXPECT_EQ(o.mask, before);
    e = s::decode_material_override(json{{"shininess", 1}}, o, true);
    ASSERT_FALSE(e);
    EXPECT_TRUE(contains(e.error().message, "material.shininess: unknown field")) << e.error().message;
    EXPECT_FALSE(s::decode_material_override(json{{"attenuation_color", {2, 0, 0}}}, o, true));
    EXPECT_FALSE(s::decode_material_override(json{{"emissive_nits", "#ff000080"}}, o, true));
    // The pre-R22.2.1 field names its replacement, strict or not.
    for (const bool strict : {true, false}) {
        e = s::decode_material_override(json{{"emissive", {5, 0, 0}}}, o, strict);
        ASSERT_FALSE(e);
        EXPECT_TRUE(contains(e.error().message, "emissive_nits")) << e.error().message;
    }
    // Lenient (scene files): unknown fields are ignored, out-of-range values
    // clamped; wrong types still fail.
    EXPECT_OK(s::decode_material_override(json{{"shininess", 1}}, o, false));
    ASSERT_OK(s::decode_material_override(
        json{{"roughness", 2}, {"attenuation_color", {2, 0.5, -1}}}, o, false));
    EXPECT_FLOAT_EQ(o.values.roughness_factor, 1.0F);
    EXPECT_EQ(glm::vec3(o.values.attenuation), glm::vec3(1.0F, 0.5F, 0.0F));
    EXPECT_FALSE(s::decode_material_override(json{{"roughness", "rough"}}, o, false));
}

TEST(MaterialOverride, PrimitiveFieldsEditThePrimitive) {
    entt::registry r;
    const entt::entity e = r.create();
    auto& prim = r.emplace<s::Primitive>(e);
    prim.roughness = 0.5F;

    s::set_entity_material_field(r, e, field("roughness"), glm::vec4(0.1F));
    EXPECT_FLOAT_EQ(r.get<s::Primitive>(e).roughness, 0.1F);
    EXPECT_FALSE(r.all_of<s::MaterialOverride>(e));

    // Factors a primitive does not own become an override on top of it.
    s::set_entity_material_field(r, e, field("clearcoat"), glm::vec4(1.0F));
    ASSERT_TRUE(r.all_of<s::MaterialOverride>(e));
    const auto p = s::effective_material_params(r, e);
    ASSERT_TRUE(p.has_value());
    EXPECT_FLOAT_EQ(p->roughness_factor, 0.1F);
    EXPECT_FLOAT_EQ(p->clearcoat_factor, 1.0F);

    // An override of a primitive field (e.g. from scene.update) is replaced by
    // a direct edit, so the primitive's own value shows again.
    ASSERT_OK(s::apply_component(r, e, "material", json{{"metallic", 1.0}}, true));
    EXPECT_FLOAT_EQ(s::effective_material_params(r, e)->metallic_factor, 1.0F);
    s::set_entity_material_field(r, e, field("metallic"), glm::vec4(0.25F));
    EXPECT_FLOAT_EQ(r.get<s::Primitive>(e).metallic, 0.25F);
    EXPECT_FLOAT_EQ(s::effective_material_params(r, e)->metallic_factor, 0.25F);

    s::clear_material_override_field(r, e, field("clearcoat"));
    EXPECT_FALSE(r.all_of<s::MaterialOverride>(e)); // empty overrides go away
}

TEST(MaterialOverride, MeshMaterialsAreOverriddenPerEntity) {
    asset::AssetManager assets;
    asset::PbrMaterialParams base;
    base.roughness_factor = 0.8F;
    base.flags = asset::material_has_base_color;
    const auto handle = cpu_material(assets, "test/shared", base);
    entt::registry r;
    const entt::entity a = r.create();
    const entt::entity b = r.create();
    r.emplace<s::MeshRenderer>(a, asset::AssetHandle<asset::MeshAsset>{}, handle);
    r.emplace<s::MeshRenderer>(b, asset::AssetHandle<asset::MeshAsset>{}, handle);
    EXPECT_FALSE(s::base_material_params(r, r.create()).has_value()); // no material

    s::set_entity_material_field(r, a, field("roughness"), glm::vec4(0.2F));
    EXPECT_FLOAT_EQ(s::effective_material_params(r, a)->roughness_factor, 0.2F);
    EXPECT_FLOAT_EQ(s::effective_material_params(r, b)->roughness_factor, 0.8F);
    EXPECT_FLOAT_EQ(handle->params.roughness_factor, 0.8F); // shared asset untouched

    // Until the store resolved it the base material is drawn. (The GPU suite
    // runs real resolves: tests/scene/material_override_gpu_test.cpp.)
    const s::MaterialOverrideStore store;
    EXPECT_EQ(store.drawn(r, a, r.get<s::MeshRenderer>(a)), &*handle);
    EXPECT_TRUE(store.needs_resolve(r));
    EXPECT_EQ(store.live_count(), 0U);

    // The codec carries the overrides; removing the component reverts.
    const json comps = s::encode_components(r, a, {});
    ASSERT_TRUE(comps.contains("material"));
    EXPECT_FLOAT_EQ(comps["material"]["roughness"].get<float>(), 0.2F);
    EXPECT_TRUE(s::remove_component(r, a, "material"));
    EXPECT_FLOAT_EQ(s::effective_material_params(r, a)->roughness_factor, 0.8F);
    EXPECT_FALSE(store.needs_resolve(r));
}

} // namespace

namespace {

// R24.3: whether decals paint the material is a field backed by the
// no_decals flag (scene JSON, remote, MCP, the editor's table).
TEST(MaterialOverride, DecalReceiverFieldIsTheNoDecalsFlag) {
    const s::MaterialFieldInfo& f = field("decal_receiver");
    asset::PbrMaterialParams base;
    EXPECT_EQ(s::material_field_value(base, f).x, 1.0F) << "receives by default";
    s::MaterialOverride o;
    ASSERT_OK(s::decode_material_override(json{{"decal_receiver", 0}}, o, true));
    EXPECT_EQ(o.mask, f.bit);
    asset::PbrMaterialParams p = s::apply_material_override(base, o);
    EXPECT_NE(p.flags & asset::material_no_decals, 0U);
    EXPECT_EQ(s::material_field_value(p, f).x, 0.0F);
    EXPECT_EQ(s::encode_material_override(o)["decal_receiver"], json(0.0F));
    // Back on: the flag clears, and no other flag moves.
    p.flags |= asset::material_double_sided;
    s::set_material_field_value(p, f, glm::vec4(1.0F, 0.0F, 0.0F, 0.0F));
    EXPECT_EQ(p.flags, asset::material_double_sided);
    EXPECT_FALSE(s::decode_material_override(json{{"decal_receiver", 2}}, o, true));
}

// R28: parallax occlusion's height scale and reference plane are material
// fields like the others (scene JSON, remote, MCP, the editor's table).
TEST(MaterialOverride, ParallaxFieldsDecodeClampAndApply) {
    s::MaterialOverride o;
    ASSERT_OK(s::decode_material_override(
        json{{"height_scale", 0.02}, {"height_reference", 0.5}}, o, true));
    EXPECT_EQ(o.mask, field("height_scale").bit | field("height_reference").bit);
    asset::PbrMaterialParams base;
    base.flags = asset::material_has_height;
    const asset::PbrMaterialParams p = s::apply_material_override(base, o);
    EXPECT_FLOAT_EQ(p.parallax.x, 0.02F);
    EXPECT_FLOAT_EQ(p.parallax.y, 0.5F);
    // The texture flag comes from the material, never from a field.
    EXPECT_EQ(p.flags, asset::material_has_height);
    EXPECT_EQ(s::encode_material_override(o)["height_scale"], json(0.02F));

    // Strict: out of range names the range; lenient clamps.
    auto e = s::decode_material_override(json{{"height_scale", 0.5}}, o, true);
    ASSERT_FALSE(e);
    EXPECT_TRUE(contains(e.error().message, "material.height_scale: expected a number in [0, 0.25]"))
        << e.error().message;
    ASSERT_OK(s::decode_material_override(json{{"height_scale", 3}, {"height_reference", -1}}, o,
                                          false));
    EXPECT_FLOAT_EQ(o.values.parallax.x, 0.25F);
    EXPECT_FLOAT_EQ(o.values.parallax.y, 0.0F);
    EXPECT_FALSE(s::decode_material_override(json{{"height_scale", "deep"}}, o, false));
    // 0 turns the relief off.
    ASSERT_OK(s::decode_material_override(json{{"height_scale", 0}}, o, true));
    EXPECT_FLOAT_EQ(s::apply_material_override(base, o).parallax.x, 0.0F);
}

} // namespace
