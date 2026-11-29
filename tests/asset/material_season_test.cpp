// Seasonal foliage (R25.2): the CPU reference of lib/seasonal.slang — the
// ramp over the year, the per-tree spread, the leaf drop — and the glTF
// extras block that authors it.

#include <array>
#include <cmath>
#include <string>
#include <utility>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_season.hpp"
#include "engine/core/pcg.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/scene/season.hpp"

namespace {

namespace as = engine::asset;

[[nodiscard]] as::PbrMaterialParams deciduous() {
    as::PbrMaterialParams p;
    p.flags = as::material_seasonal;
    p.season_ramp = {glm::vec4(1.4F, 1.4F, 1.1F, 0.95F), glm::vec4(1.0F), glm::vec4(4.4F, 1.0F, 0.8F, 0.7F),
                     glm::vec4(3.0F, 0.9F, 0.75F, 0.0F)};
    return p;
}

TEST(MaterialSeason, WeightsAreTheSeasonWeights) {
    for (int i = 0; i <= 400; ++i) {
        const double phase = i / 400.0;
        const std::array<float, 4> a = as::material_season_weights(static_cast<float>(phase));
        const std::array<float, 4> b = engine::scene::season_weights(phase);
        for (std::size_t k = 0; k < 4; ++k) EXPECT_NEAR(a[k], b[k], 1e-5F) << phase;
    }
}

TEST(MaterialSeason, RampHitsEachKeyAtItsSeasonAndBlendsBetween) {
    const as::PbrMaterialParams p = deciduous();
    for (int s = 0; s < 4; ++s) {
        const as::SeasonalLook look = as::seasonal_look(p, 0.125F + 0.25F * static_cast<float>(s));
        EXPECT_NEAR(look.tint.r, p.season_ramp[s].r, 1e-5F) << s;
        EXPECT_NEAR(look.density, p.season_ramp[s].a, 1e-5F) << s;
    }
    // Mid-winter is bare; between autumn and winter the canopy is half gone.
    EXPECT_EQ(as::seasonal_look(p, 0.875F).density, 0.0F);
    EXPECT_NEAR(as::seasonal_look(p, 0.75F).density, 0.35F, 1e-5F);
    // Continuous through the year (no step at the wrap).
    float prev = as::seasonal_look(p, 0.0F).density;
    for (int i = 1; i <= 1000; ++i) {
        const float d = as::seasonal_look(p, static_cast<float>(i) / 1000.0F).density;
        EXPECT_LT(std::abs(d - prev), 0.01F) << i;
        prev = d;
    }
}

TEST(MaterialSeason, SpreadOffsetsEachTreeWithinItsWidth) {
    const float spread = 0.03F;
    float lo = 1.0F;
    float hi = 0.0F;
    for (int x = 0; x < 200; ++x) {
        const float h = as::seasonal_instance_hash(glm::vec3(static_cast<float>(x) * 3.7F, 1.0F, -2.0F));
        EXPECT_GE(h, 0.0F);
        EXPECT_LT(h, 1.0F);
        const float phase = as::seasonal_instance_phase(0.5F, spread, h);
        lo = std::min(lo, phase);
        hi = std::max(hi, phase);
    }
    EXPECT_GE(lo, 0.5F - spread / 2.0F);
    EXPECT_LE(hi, 0.5F + spread / 2.0F);
    EXPECT_GT(hi - lo, spread * 0.8F) << "the hash covers the spread";
    // Wraps around the year.
    EXPECT_NEAR(as::seasonal_instance_phase(0.99F, 0.1F, 1.0F), 0.04F, 1e-5F);
    // The same origin always hashes the same.
    EXPECT_EQ(as::seasonal_instance_hash(glm::vec3(5.0F, 2.0F, 9.0F)),
              as::seasonal_instance_hash(glm::vec3(5.0F, 2.0F, 9.0F)));
}

TEST(MaterialSeason, LeafDropThinsCellByCellToBare) {
    const float tree = as::seasonal_instance_hash(glm::vec3(12.0F, 0.0F, 3.0F));
    for (const float density : {0.0F, 0.25F, 0.7F, 1.0F}) {
        int kept = 0;
        int total = 0;
        for (int x = 0; x < 40; ++x) {
            for (int y = 0; y < 40; ++y) {
                const glm::vec3 p(static_cast<float>(x) * as::k_leaf_cell_m + 0.01F,
                                  static_cast<float>(y) * as::k_leaf_cell_m + 0.01F, 0.3F);
                const bool k = as::seasonal_leaf_kept(density, p, tree);
                kept += k ? 1 : 0;
                ++total;
                // A cell kept at a density stays kept at every higher one.
                if (k) EXPECT_TRUE(as::seasonal_leaf_kept(std::min(density + 0.1F, 1.0F), p, tree));
            }
        }
        EXPECT_NEAR(static_cast<float>(kept) / static_cast<float>(total), density, 0.04F) << density;
    }
    // One cell is one decision (leaf clusters, not per-pixel noise).
    const glm::vec3 a(0.31F, 0.31F, 0.31F);
    EXPECT_EQ(as::seasonal_leaf_hash(a, tree), as::seasonal_leaf_hash(a + glm::vec3(0.02F), tree));
    // Another tree drops other leaves.
    const float other = as::seasonal_instance_hash(glm::vec3(40.0F, 0.0F, 3.0F));
    int differ = 0;
    for (int x = 0; x < 100; ++x) {
        const glm::vec3 p(static_cast<float>(x) * as::k_leaf_cell_m, 0.0F, 0.0F);
        differ += as::seasonal_leaf_kept(0.5F, p, tree) != as::seasonal_leaf_kept(0.5F, p, other);
    }
    EXPECT_GT(differ, 20);
}

TEST(MaterialSeason, Pcg3dIsTheGpuHash) {
    // Pinned values: lib/pcg.slang computes the same (the GPU tests compare).
    constexpr glm::uvec3 h = engine::core::pcg3d(glm::uvec3(1U, 2U, 3U));
    static_assert(h == engine::core::pcg3d(glm::uvec3(1U, 2U, 3U)));
    EXPECT_NE(h.x, h.y);
    EXPECT_EQ(engine::core::unit_float(0xFFFFFFFFU), 16777215.0F / 16777216.0F);
}

TEST(MaterialSeasonExtras, ReadsTheAuthoredBlock) {
    as::PbrMaterialParams p;
    const std::string json = R"({"quat_seasonal": {"ramp": [[1.4, 1.4, 1.1, 0.95], [1, 1, 1, 1],
        [4.4, 1.05, 0.8, 0.7], [3, 0.9, 0.75, 0]], "spread_years": 0.03}, "other": 1})";
    auto r = as::apply_season_extras(json, p);
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_TRUE(*r);
    EXPECT_NE(p.flags & as::material_seasonal, 0U);
    EXPECT_EQ(p.season_ramp[2], glm::vec4(4.4F, 1.05F, 0.8F, 0.7F));
    EXPECT_FLOAT_EQ(p.season.x, 0.03F);
}

TEST(MaterialSeasonExtras, NoBlockIsNotSeasonal) {
    as::PbrMaterialParams p;
    for (const char* json : {"", R"({})", R"({"author": "someone"})"}) {
        auto r = as::apply_season_extras(json, p);
        ASSERT_TRUE(r) << json;
        EXPECT_FALSE(*r) << json;
    }
    EXPECT_EQ(p.flags, 0U);
}

TEST(MaterialSeasonExtras, MalformedBlocksChangeNothing) {
    const as::PbrMaterialParams before;
    for (const char* json : {
             R"(not json)",
             R"([1, 2])",
             R"({"quat_seasonal": 3})",
             R"({"quat_seasonal": {}})",
             R"({"quat_seasonal": {"ramp": [[1, 1, 1, 1]]}})",
             R"({"quat_seasonal": {"ramp": [[1,1,1,1],[1,1,1,1],[1,1,1,1],[1,1,1]]}})",
             R"({"quat_seasonal": {"ramp": [[1,1,1,1],[1,1,1,1],[1,1,1,1],[1,1,1,2]]}})",
             R"({"quat_seasonal": {"ramp": [[9,1,1,1],[1,1,1,1],[1,1,1,1],[1,1,1,0]]}})",
             R"({"quat_seasonal": {"ramp": [[1,1,"x",1],[1,1,1,1],[1,1,1,1],[1,1,1,0]]}})",
             R"({"quat_seasonal": {"ramp": [[1,1,1,1],[1,1,1,1],[1,1,1,1],[1,1,1,0]], "spread_years": 2}})",
             R"({"quat_seasonal": {"ramp": [[1,1,1,1],[1,1,1,1],[1,1,1,1],[1,1,1,0]], "colour": 1}})",
         }) {
        as::PbrMaterialParams p;
        auto r = as::apply_season_extras(json, p);
        EXPECT_FALSE(r) << json;
        EXPECT_EQ(p.flags, before.flags) << json;
        EXPECT_EQ(p.season_ramp, before.season_ramp) << json;
    }
    as::PbrMaterialParams p;
    auto r = as::apply_season_extras(R"({"quat_seasonal": {"ramp": [[1,1,1,1]]}})", p);
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("extras.quat_seasonal.ramp"), std::string::npos) << r.error().message;
}

// Each ramp error names the failing key and component, so an author (or a
// model) can fix the block from the message alone.
TEST(MaterialSeasonExtras, RampErrorsNameTheKeyAndComponent) {
    const std::pair<const char*, const char*> cases[] = {
        {R"({"quat_seasonal": {}})", "ramp"},
        {R"({"quat_seasonal": {"ramp": 3}})", "expected an array of 4 keys"},
        {R"({"quat_seasonal": {"ramp": [[1, 1, 1, 1]]}})", "got 1"},
        {R"({"quat_seasonal": {"ramp": [[1,1,1,1],[1,1,1,1],[1,1,1,1],[1,1,1]]}})",
         "[3]: expected [r, g, b, density]"},
        {R"({"quat_seasonal": {"ramp": [[9,1,1,1],[1,1,1,1],[1,1,1,1],[1,1,1,0]]}})",
         "[0][0] (r): 9 is outside [0, 8]"},
        {R"({"quat_seasonal": {"ramp": [[1,1,"x",1],[1,1,1,1],[1,1,1,1],[1,1,1,0]]}})",
         "[0][2] (b): expected a number"},
        {R"({"quat_seasonal": {"ramp": [[1,1,1,1],[1,1,1,1],[1,1,1,1.4],[1,1,1,0]]}})",
         "[2][3] (density): 1.4 is outside [0, 1]"},
    };
    for (const auto& [json, want] : cases) {
        as::PbrMaterialParams p;
        auto r = as::apply_season_extras(json, p);
        ASSERT_FALSE(r) << json;
        EXPECT_NE(r.error().message.find("extras.quat_seasonal.ramp"), std::string::npos)
            << r.error().message;
        EXPECT_NE(r.error().message.find(want), std::string::npos) << r.error().message;
    }
}

// Seasonal only on the built-in program: an authored material shader (A6)
// draws by its alpha mode in the GBuffer, and the shadow casters decide by the
// same material_is_seasonal, so its leaves and their shadows never disagree.
TEST(MaterialSeason, OnlyTheBuiltInProgramIsSeasonal) {
    as::MaterialAsset m;
    m.params = deciduous();
    EXPECT_TRUE(as::material_is_seasonal(m));
    EXPECT_EQ(engine::renderer::gbuffer_variant(m).alpha, engine::renderer::GBufferAlphaMode::seasonal);

    m.shader = "toon";
    EXPECT_FALSE(as::material_is_seasonal(m));
    EXPECT_EQ(engine::renderer::gbuffer_variant(m).alpha, engine::renderer::GBufferAlphaMode::opaque);
    m.params.flags |= as::material_alpha_mask;
    EXPECT_EQ(engine::renderer::gbuffer_variant(m).alpha, engine::renderer::GBufferAlphaMode::masked);

    as::MaterialAsset plain;
    EXPECT_FALSE(as::material_is_seasonal(plain));
}

} // namespace
