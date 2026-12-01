// Standing water (R14.1; issues #202, #255): the CPU mirror of
// lib/standing_water.slang. On a synthetic bowl the terrain attributes'
// concavity and flow fill the centre first; off the terrain the R13.1 noise
// field is unchanged; grass gives way on the water and its muddy margin.

#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/standing_water.hpp"
#include "engine/renderer/terrain_material_gpu.hpp"

namespace {

namespace sw = engine::renderer::standing_water;

constexpr float k_flooded = 0.45F; // WeatherSurfaces::puddle_level() when soaked

// A 65 x 65 tile, 1 m texels: a 1.5 m deep bowl of radius 16 m in flat ground
// (a gentle one: concavity ~0.18 throughout, so only the catchment tells its
// floor from its sides).
constexpr std::uint32_t k_res = 65;

std::vector<float> bowl_heights() {
    std::vector<float> h(k_res * k_res);
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            const float r = glm::length(glm::vec2(x, z) - glm::vec2(32.0F));
            const float t = std::min(r / 16.0F, 1.0F);
            h[z * k_res + x] = -1.5F * (1.0F - t * t);
        }
    }
    return h;
}

// The bowl's ground water at texel (x, z), as the attribute bake gives it.
struct Bowl {
    std::vector<glm::vec2> attributes =
        engine::renderer::terrain_attributes_reference(bowl_heights(), k_res, 1.0F, 24);
    [[nodiscard]] sw::GroundWater at(std::uint32_t x, std::uint32_t z) const {
        // (r, g) = (concavity * 0.5 + 0.5, flow), as the image stores them.
        return sw::from_attributes(attributes[z * k_res + x], 1.0F);
    }
    [[nodiscard]] float height(std::uint32_t x, std::uint32_t z) const {
        return sw::height(glm::vec2(x, z), at(x, z));
    }
};

TEST(StandingWater, ABowlFillsFromTheCentre) {
    const Bowl bowl;
    // Mean puddle height by distance from the centre: rises outward.
    float ring_mean[4]{};
    int ring_count[4]{};
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            const float r = glm::length(glm::vec2(x, z) - glm::vec2(32.0F));
            const int ring = r < 6.0F ? 0 : r < 12.0F ? 1 : r < 22.0F ? 2 : r < 30.0F ? 3 : -1;
            if (ring < 0) continue;
            ring_mean[ring] += bowl.height(x, z);
            ++ring_count[ring];
        }
    }
    for (int i = 0; i < 4; ++i) ring_mean[i] /= static_cast<float>(ring_count[i]);
    EXPECT_LT(ring_mean[0], ring_mean[2]);
    EXPECT_LT(ring_mean[1], ring_mean[2]);
    EXPECT_LT(ring_mean[2], ring_mean[3]) << "the flat ground around the bowl stays dry longest";

    // Flooded, the centre is open water and the flat ground beyond the rim
    // (no concavity, little flow) is dry.
    std::uint32_t centre_wet = 0;
    std::uint32_t centre = 0;
    std::uint32_t outside_wet = 0;
    std::uint32_t outside = 0;
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            const float r = glm::length(glm::vec2(x, z) - glm::vec2(32.0F));
            const float cover = sw::cover(k_flooded, 1.0F, glm::vec2(x, z), bowl.at(x, z));
            if (r < 4.0F) {
                ++centre;
                centre_wet += cover > 0.99F ? 1U : 0U;
            } else if (r > 24.0F && x > 4 && z > 4 && x < k_res - 5 && z < k_res - 5) {
                ++outside;
                outside_wet += cover > 0.0F ? 1U : 0U;
            }
        }
    }
    EXPECT_GT(centre_wet, centre * 9 / 10) << "water stands in the bowl";
    ASSERT_GT(outside, 0U);
    EXPECT_EQ(outside_wet, 0U) << "none on flat ground beyond it";
}

TEST(StandingWater, RisingWaterOnlyGrowsThePuddles) {
    const Bowl bowl;
    for (std::uint32_t z = 0; z < k_res; z += 3) {
        for (std::uint32_t x = 0; x < k_res; x += 3) {
            float last = 0.0F;
            for (float level = 0.05F; level <= k_flooded; level += 0.05F) {
                const float c = sw::cover(level, 1.0F, glm::vec2(x, z), bowl.at(x, z));
                ASSERT_GE(c, last) << "at (" << x << ", " << z << ") level " << level;
                last = c;
            }
        }
    }
}

TEST(StandingWater, DrainageLinesFillAfterHollows) {
    const glm::vec2 xz(3.7F, -8.2F);
    const sw::GroundWater hollow{.concavity = 0.8F, .flow = 0.0F, .terrain = 1.0F};
    const sw::GroundWater channel{.concavity = 0.0F, .flow = 1.0F, .terrain = 1.0F};
    const sw::GroundWater flat{.concavity = 0.0F, .flow = 0.0F, .terrain = 1.0F};
    const sw::GroundWater crest{.concavity = -0.6F, .flow = 0.0F, .terrain = 1.0F};
    EXPECT_LT(sw::height(xz, hollow), sw::height(xz, channel));
    EXPECT_LT(sw::height(xz, channel), sw::height(xz, flat));
    EXPECT_GE(sw::height(xz, crest), sw::height(xz, flat));
    // Flat ground and crests never flood: the field's minimum there is above
    // the soaked water level.
    for (int i = 0; i < 400; ++i) {
        const glm::vec2 p(static_cast<float>(i) * 1.37F, static_cast<float>(i % 17) * 2.9F);
        EXPECT_EQ(sw::cover(k_flooded, 1.0F, p, flat), 0.0F) << i;
    }
}

TEST(StandingWater, OffTheTerrainTheNoiseFieldStands) {
    // R13.1's field, bit for bit: meshes (the porch path) render as before.
    for (int i = 0; i < 200; ++i) {
        const glm::vec2 p(static_cast<float>(i) * 0.731F - 40.0F, static_cast<float>(i) * 0.377F);
        const sw::GroundWater g{.concavity = 0.9F, .flow = 1.0F, .terrain = 0.0F};
        EXPECT_EQ(sw::height(p, g), sw::noise_height(p));
    }
}

TEST(StandingWater, GrassGivesWayOnWaterAndItsMuddyMargin) {
    const glm::vec2 xz(1.0F, 2.0F);
    const sw::GroundWater hollow{.concavity = 1.0F, .flow = 1.0F, .terrain = 1.0F};
    // Dry weather: no effect at all.
    EXPECT_EQ(sw::grass_keep(0.0F, 1.0F, xz, hollow), 1.0F);
    EXPECT_EQ(sw::cover(0.0F, 1.0F, xz, hollow), 0.0F);
    // Open water: no grass.
    ASSERT_GT(sw::cover(k_flooded, 1.0F, xz, hollow), 0.99F);
    EXPECT_EQ(sw::grass_keep(k_flooded, 1.0F, xz, hollow), 0.0F);
    // Steep ground holds no water and keeps its grass.
    EXPECT_EQ(sw::grass_keep(k_flooded, 0.8F, xz, hollow), 1.0F);
    // Just above the shoreline (depth -mud/2 .. 0): the margin, thinned.
    const sw::GroundWater dip{.concavity = 0.25F, .flow = 0.0F, .terrain = 1.0F};
    const float h = sw::height(xz, dip);
    const float margin_level = h - 0.5F * sw::k_mud;
    ASSERT_GT(margin_level, 0.0F);
    EXPECT_EQ(sw::cover(margin_level, 1.0F, xz, dip), 0.0F) << "no water yet";
    const float keep = sw::grass_keep(margin_level, 1.0F, xz, dip);
    EXPECT_GT(keep, 0.0F);
    EXPECT_LT(keep, 1.0F) << "but the grass already thins";
}

} // namespace
