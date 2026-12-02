// How far the bound terrain tiles shape the puddles (R14.1, review N2):
// puddle_terrain_reach binds the nearest tiles and stops their influence
// short of the nearest tile it leaves out, so the switch to the noise field
// is a soft circle the weather GBuffer pass fades over, not a tile edge.

#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/weather_gbuffer_pass.hpp"

namespace {

namespace r = engine::renderer;

// A non-null stand-in handle (never used as an image view).
VkImageView fake_view(std::uint64_t v) {
    VkImageView h{};
    static_assert(sizeof(h) == sizeof(v));
    std::memcpy(&h, &v, sizeof(h));
    return h;
}

// A loaded 100 m tile at grid cell (i, j) (views are stand-ins: only their
// presence matters here).
r::TerrainHeightTile tile_at(int i, int j) {
    r::TerrainHeightTile t;
    t.view = fake_view(1);
    t.attributes = fake_view(2);
    t.origin_xz = {static_cast<float>(i) * 100.0F, static_cast<float>(j) * 100.0F};
    t.size_m = 100.0F;
    t.resolution = 65;
    return t;
}

TEST(PuddleTerrainReach, AllCandidatesBoundReachTheRadius) {
    const std::vector<r::TerrainHeightTile> tiles{tile_at(0, 0), tile_at(-1, 0)};
    const r::PuddleTerrainReach reach = r::puddle_terrain_reach(tiles, {10.0F, 50.0F}, 2000.0F);
    EXPECT_EQ(reach.count, 2U);
    EXPECT_FLOAT_EQ(reach.reach_m, 2000.0F);
}

TEST(PuddleTerrainReach, TheNearestTileLeftOutBoundsTheReach) {
    // Nearest first from (50, 50): the tile under the camera, its three
    // edge neighbours and a corner one; the fifth is left out.
    const std::vector<r::TerrainHeightTile> tiles{tile_at(0, 0), tile_at(1, 0), tile_at(0, 1),
                                                  tile_at(-1, 0), tile_at(1, 1)};
    const r::PuddleTerrainReach reach = r::puddle_terrain_reach(tiles, {50.0F, 70.0F}, 2000.0F);
    EXPECT_EQ(reach.count, r::k_weather_terrain_tiles);
    // Tile (1, 1) spans [100, 200] x [100, 200]: its nearest point to
    // (50, 70) is (100, 100), sqrt(50^2 + 30^2) m away.
    EXPECT_NEAR(reach.reach_m, glm::length(glm::vec2(50.0F, 30.0F)), 1e-3F);
}

TEST(PuddleTerrainReach, UnusableTilesAreSkipped) {
    r::TerrainHeightTile unbaked = tile_at(1, 0);
    unbaked.attributes = VK_NULL_HANDLE;
    const std::vector<r::TerrainHeightTile> tiles{tile_at(0, 0), unbaked};
    const r::PuddleTerrainReach reach = r::puddle_terrain_reach(tiles, {50.0F, 50.0F}, 500.0F);
    EXPECT_EQ(reach.count, 1U);
    EXPECT_FLOAT_EQ(reach.reach_m, 500.0F);
}

TEST(PuddleTerrainReach, NoTilesAndBadRadii) {
    EXPECT_EQ(r::puddle_terrain_reach({}, {0.0F, 0.0F}, 100.0F).count, 0U);
    EXPECT_FLOAT_EQ(r::puddle_terrain_reach({}, {0.0F, 0.0F}, -5.0F).reach_m, 0.0F);
    EXPECT_FLOAT_EQ(r::puddle_terrain_reach({}, {0.0F, 0.0F}, std::numeric_limits<float>::quiet_NaN()).reach_m,
                    0.0F);
}

} // namespace
