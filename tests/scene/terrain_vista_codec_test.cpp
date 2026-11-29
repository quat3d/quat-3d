// Terrain codec: the vista synthesis fields (R27.1) — round trip, ranges,
// precise errors and the regenerate flag.

#include <string>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "support/expect_ok.hpp"

namespace {

using engine::scene::apply_component;
using engine::scene::encode_components;
using json = nlohmann::json;
namespace s = engine::scene;
namespace t = engine::terrain;

class TerrainVistaCodec : public ::testing::Test {
protected:
    entt::registry r;
    entt::entity   e = r.create();

    [[nodiscard]] auto apply(const json& v) { return apply_component(r, e, "terrain", v, true); }
    [[nodiscard]] const s::Terrain& terrain() const { return r.get<s::Terrain>(e); }
};

TEST_F(TerrainVistaCodec, ClassicByDefaultWithoutVistaFields) {
    ASSERT_OK(apply({{"seed", 3}}));
    EXPECT_EQ(terrain().params.synthesis, t::Synthesis::classic);
    const json out = encode_components(r, e, {})["terrain"];
    EXPECT_EQ(out["synthesis"], "classic");
    EXPECT_FALSE(out.contains("relief")) << "classic terrains do not carry vista fields";
}

TEST_F(TerrainVistaCodec, VistaFieldsRoundTrip) {
    const json in = {{"synthesis", "vista"},         {"relief", 2800},
                     {"ridge_sharpness", 0.8},       {"detail", 0.12},
                     {"gullies", 0.7},               {"world_seed", 99},
                     {"world_size", 40000},          {"world_resolution", 257},
                     {"uplift", 1.5},                {"stream_power_steps", 800},
                     {"stream_power_k", 2.0}};
    ASSERT_OK(apply(in));
    const t::VistaParams& v = terrain().params.vista;
    EXPECT_EQ(terrain().params.synthesis, t::Synthesis::vista);
    EXPECT_FLOAT_EQ(v.relief_m, 2800.0F);
    EXPECT_FLOAT_EQ(v.ridge_sharpness, 0.8F);
    EXPECT_EQ(v.world_seed, 99U);
    EXPECT_EQ(v.world_resolution, 257U);
    EXPECT_EQ(v.stream_power_steps, 800U);

    const json out = encode_components(r, e, {})["terrain"];
    for (const auto& [key, value] : in.items()) {
        if (value.is_number()) {
            EXPECT_NEAR(out[key].get<double>(), value.get<double>(), 1e-4) << key;
        } else {
            EXPECT_EQ(out[key], value) << key;
        }
    }
    // Re-applying the encoding changes nothing.
    entt::registry r2;
    const entt::entity e2 = r2.create();
    ASSERT_OK(apply_component(r2, e2, "terrain", out, true));
    EXPECT_TRUE(t::same_shape(r2.get<s::Terrain>(e2).params, terrain().params));
}

TEST_F(TerrainVistaCodec, RejectsOutOfRangeValuesWithTheFieldName) {
    const auto error_of = [&](const json& v) {
        auto result = apply(v);
        return result ? std::string() : result.error().message;
    };
    EXPECT_NE(error_of({{"relief", 99999}}).find("relief"), std::string::npos);
    EXPECT_NE(error_of({{"ridge_sharpness", 1.5}}).find("ridge_sharpness"), std::string::npos);
    EXPECT_NE(error_of({{"world_resolution", 512}}).find("odd"), std::string::npos);
    EXPECT_NE(error_of({{"world_resolution", 9000}}).find("world_resolution"), std::string::npos);
    EXPECT_NE(error_of({{"stream_power_steps", -1}}).find("stream_power_steps"), std::string::npos);
    EXPECT_NE(error_of({{"synthesis", "fractal"}}).find("synthesis"), std::string::npos);
    EXPECT_NE(error_of({{"world_size", "big"}}).find("world_size"), std::string::npos);
}

// The world pass costs world_resolution² x stream_power_steps; each is in
// range on its own at 1025 and 4000, but not together (the reviewer's case).
TEST_F(TerrainVistaCodec, BoundsTheWorldPassProduct) {
    const auto error_of = [&](const json& v) {
        auto result = apply(v);
        return result ? std::string() : result.error().message;
    };
    ASSERT_OK(apply({{"synthesis", "vista"}, {"world_resolution", 1025}, {"stream_power_steps", 1000}}));
    const std::string both = error_of({{"world_resolution", 1025}, {"stream_power_steps", 4000}});
    EXPECT_NE(both.find("stream_power_steps"), std::string::npos) << both;
    EXPECT_NE(both.find("world_resolution"), std::string::npos) << both;
    EXPECT_NE(both.find("stream_power_steps <= 1000"), std::string::npos) << both;
    // Raising the resolution alone blames it, with the steps that fit there.
    ASSERT_OK(apply({{"world_resolution", 513}, {"stream_power_steps", 3992}}));
    const std::string res = error_of({{"world_resolution", 1025}});
    EXPECT_NE(res.find("world_resolution: "), std::string::npos) << res;
    EXPECT_NE(res.find("stream_power_steps <= 1000"), std::string::npos) << res;
    EXPECT_EQ(t::max_stream_power_steps_at(513), 3992U);
    EXPECT_EQ(t::max_stream_power_steps_at(257), t::max_stream_power_steps);
}

TEST_F(TerrainVistaCodec, ShapeChangesRegenerate) {
    ASSERT_OK(apply({{"synthesis", "vista"}}));
    r.get<s::Terrain>(e).regenerate = false;
    ASSERT_OK(apply({{"ridge_sharpness", 0.9}}));
    EXPECT_TRUE(terrain().regenerate);
    r.get<s::Terrain>(e).regenerate = false;
    ASSERT_OK(apply({{"snowline", 300}}));
    EXPECT_FALSE(terrain().regenerate) << "shading does not regenerate";
}

TEST_F(TerrainVistaCodec, VistaBlocksCountAgainstTheErosionLimit) {
    // 1025² at 5000 steps is the classic limit; vista erodes larger blocks.
    ASSERT_OK(apply({{"resolution", 1025}, {"erosion_steps", 5000}}));
    EXPECT_FALSE(apply({{"synthesis", "vista"}}));
    ASSERT_OK(apply({{"synthesis", "vista"}, {"erosion_steps", 2500}}));
}

} // namespace
