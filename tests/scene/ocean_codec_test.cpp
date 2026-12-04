// Ocean and Buoyancy component codecs (R16.1, R16.2): scene files, scene.* remote
// methods, Lua and the editor read and write the ocean through them.

#include <string>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/ocean.hpp"
#include "support/expect_ok.hpp"

namespace {

using json = nlohmann::json;
namespace s = engine::scene;

class OceanCodec : public ::testing::Test {
protected:
    entt::registry r;
    entt::entity   e = r.create();

    [[nodiscard]] auto apply(const json& v, bool strict = true) {
        return s::apply_component(r, e, "ocean", v, strict);
    }
    [[nodiscard]] const s::Ocean& ocean() const { return r.get<s::Ocean>(e); }
};

TEST_F(OceanCodec, RoundTripsEveryField) {
    const json authored = {{"enabled", false},         {"wind_from_weather", false},
                           {"wind_speed", 14.0},       {"wind_dir_deg", -20.0},
                           {"fetch_km", 300.0},        {"depth_m", 40.0},
                           {"peak_enhancement", 2.0},  {"swell", 0.5},
                           {"amplitude", 1.5},         {"choppiness", 1.1},
                           {"seed", 77},               {"resolution", 128},
                           {"cascade_m", {300.0, 60.0, 12.0}},
                           {"absorption", {0.5, 0.1, 0.05}},
                           {"scattering", {0.01, 0.02, 0.03}},
                           {"subsurface", 0.5},        {"foam", 2.0},
                           {"foam_decay_s", 4.0},      {"wake_foam", 0.5},
                           {"roughness", 0.05},
                           {"density_kg_m3", 1000.0},  {"physics_cascades", 3}};
    ASSERT_OK(apply(authored));
    EXPECT_FALSE(ocean().enabled);
    EXPECT_EQ(ocean().resolution, 128U);
    EXPECT_FLOAT_EQ(ocean().cascade_m.y, 60.0F);
    EXPECT_EQ(ocean().physics_cascades, 3);
    const json back = s::encode_components(r, e)["ocean"];
    for (const auto& [key, value] : authored.items()) {
        if (value.is_array()) {
            for (std::size_t i = 0; i < value.size(); ++i) {
                EXPECT_NEAR(back[key][i].get<double>(), value[i].get<double>(), 1e-6) << key;
            }
        } else if (value.is_number()) {
            EXPECT_NEAR(back[key].get<double>(), value.get<double>(), 1e-6) << key;
        } else {
            EXPECT_EQ(back[key], value) << key;
        }
    }
}

TEST_F(OceanCodec, RejectsInvalidLayoutsAndRanges) {
    EXPECT_FALSE(apply({{"resolution", 100}}));
    EXPECT_FALSE(apply({{"resolution", 512}}));
    EXPECT_FALSE(apply({{"cascade_m", {50.0, 85.0, 15.0}}})); // must shrink
    // 64 texels cannot hold the default 500 m cascade's band.
    EXPECT_FALSE(apply({{"resolution", 64}}));
    EXPECT_FALSE(apply({{"swell", 2.0}}));
    EXPECT_FALSE(apply({{"physics_cascades", 0}}));
    EXPECT_FALSE(apply({{"tide", 1.0}}));
    ASSERT_OK(apply({{"resolution", 64}, {"cascade_m", {200.0, 40.0, 8.0}}}));
}

TEST_F(OceanCodec, OnePerScene) {
    ASSERT_OK(apply(json::object()));
    const entt::entity other = r.create();
    const auto second = s::apply_component(r, other, "ocean", json::object(), true);
    ASSERT_FALSE(second);
    EXPECT_NE(second.error().message.find("already has its ocean"), std::string::npos);
    // Editing the owner still works.
    ASSERT_OK(apply({{"swell", 0.3}}));
}

TEST(BuoyancyCodec, RoundTripsAndValidates) {
    entt::registry r;
    const entt::entity e = r.create();
    ASSERT_OK(s::apply_component(r, e, "buoyancy",
                                 {{"hull", "box"},
                                  {"half_extents", {2.0, 0.5, 6.0}},
                                  {"resolution_m", 0.25},
                                  {"volume_scale", 0.8},
                                  {"pressure_drag", 1.5},
                                  {"suction_drag", 0.2},
                                  {"skin_friction", 2.0},
                                  {"added_mass", 1.0},
                                  {"linear_drag", 2.0},
                                  {"angular_drag", 3.0},
                                  {"wave_relative", false},
                                  {"slamming", 1.5},
                                  {"slam_accel_max", 250.0}},
                                 true));
    const s::Buoyancy& b = r.get<s::Buoyancy>(e);
    EXPECT_EQ(b.hull, s::BuoyancyHull::box);
    EXPECT_FLOAT_EQ(b.half_extents.z, 6.0F);
    EXPECT_FLOAT_EQ(b.added_mass, 1.0F);
    const json back = s::encode_components(r, e)["buoyancy"];
    EXPECT_EQ(back["hull"], "box");
    EXPECT_NEAR(back["volume_scale"].get<double>(), 0.8, 1e-6);
    EXPECT_NEAR(back["resolution_m"].get<double>(), 0.25, 1e-6);
    EXPECT_NEAR(back["angular_drag"].get<double>(), 3.0, 1e-6);
    EXPECT_EQ(back["wave_relative"], false); // R16.3
    EXPECT_NEAR(back["slamming"].get<double>(), 1.5, 1e-6);
    EXPECT_NEAR(back["slam_accel_max"].get<double>(), 250.0, 1e-6);
    // Round trip through a fresh entity gives the same fields.
    const entt::entity copy = r.create();
    ASSERT_OK(s::apply_component(r, copy, "buoyancy", back, true));
    EXPECT_EQ(s::encode_components(r, copy)["buoyancy"], back);
    // The defaults float on the collider.
    const entt::entity plain = r.create();
    ASSERT_OK(s::apply_component(r, plain, "buoyancy", json::object(), true));
    EXPECT_EQ(r.get<s::Buoyancy>(plain).hull, s::BuoyancyHull::collider);
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"half_extents", {0.0, 1.0, 1.0}}}, true));
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"hull", "mesh"}}, true));
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"resolution_m", 0.001}}, true));
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"added_mass", 3.0}}, true));
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"linear_drag", -1.0}}, true));
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"slamming", 5.0}}, true));
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"slam_accel_max", 0.5}}, true));
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"wave_relative", 1}}, true));
    // R16.1 scenes still load: `drag` is the linear drag, `samples` is read
    // (and range-checked) but no longer used; neither is written back.
    const entt::entity old = r.create();
    ASSERT_OK(s::apply_component(r, old, "buoyancy",
                                 {{"half_extents", {2.0, 0.5, 6.0}}, {"samples", 6}, {"drag", 2.5},
                                  {"volume_scale", 0.8}},
                                 true));
    EXPECT_FLOAT_EQ(r.get<s::Buoyancy>(old).linear_drag, 2.5F);
    EXPECT_FLOAT_EQ(r.get<s::Buoyancy>(old).volume_scale, 0.8F);
    // ... and it floated its authored box, not the collider.
    EXPECT_EQ(r.get<s::Buoyancy>(old).hull, s::BuoyancyHull::box);
    EXPECT_EQ(r.get<s::Buoyancy>(old).half_extents, glm::vec3(2.0F, 0.5F, 6.0F));
    const json old_back = s::encode_components(r, old)["buoyancy"];
    EXPECT_FALSE(old_back.contains("samples"));
    EXPECT_FALSE(old_back.contains("drag"));
    EXPECT_EQ(old_back["hull"], "box");
    EXPECT_EQ(old_back["half_extents"], json({2.0, 0.5, 6.0}));
    const entt::entity again = r.create();
    ASSERT_OK(s::apply_component(r, again, "buoyancy", old_back, true));
    EXPECT_EQ(r.get<s::Buoyancy>(again).hull, s::BuoyancyHull::box);
    EXPECT_EQ(r.get<s::Buoyancy>(again).half_extents, glm::vec3(2.0F, 0.5F, 6.0F));
    // An explicit hull wins over the legacy keys.
    const entt::entity both = r.create();
    ASSERT_OK(s::apply_component(r, both, "buoyancy", {{"hull", "collider"}, {"drag", 1.0}}, true));
    EXPECT_EQ(r.get<s::Buoyancy>(both).hull, s::BuoyancyHull::collider);
    EXPECT_FALSE(s::apply_component(r, e, "buoyancy", {{"samples", 9}}, true));
}

} // namespace
