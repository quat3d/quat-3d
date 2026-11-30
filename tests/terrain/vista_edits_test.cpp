// Terrain edit layers (G19.1) on vista tiles (R27.1): stamps apply on top of
// the multi-scale synthesis and erosion output, and survive a shape change
// (the regenerated tile is brought back to the edit list).

#include <cmath>
#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

#include "engine/terrain/edit_sync.hpp"
#include "engine/terrain/edits.hpp"
#include "engine/terrain/generator.hpp"

namespace {

using namespace engine::terrain;

[[nodiscard]] TerrainParams vista(float relief) {
    TerrainParams p;
    p.synthesis = Synthesis::vista;
    p.erosion_model = ErosionModel::grid;
    p.resolution = 129;
    p.tile_size_m = 4096.0F;
    p.base_frequency = 3.0F;
    p.grid.iterations = 20;
    p.grid.relax_cycles = 1;
    p.grid.talus = 1.2F;
    p.vista.world_resolution = 129;
    p.vista.world_size_m = 32768.0F;
    p.vista.stream_power_steps = 100;
    p.vista.relief_m = relief;
    return p;
}

// A level pad (flatten to 500 m) and a dirt patch, both inside tile (0, 0).
[[nodiscard]] std::vector<TerrainStamp> stamps() {
    TerrainStamp pad;
    pad.id = 1;
    pad.shape = StampShape::circle;
    pad.points = {glm::vec2(-400.0F, 300.0F)};
    pad.radius = 300.0F;
    pad.falloff = 100.0F;
    pad.op = StampOp::flatten;
    pad.strength = 1.0F;
    pad.height = 500.0F;
    TerrainStamp dirt;
    dirt.id = 2;
    dirt.shape = StampShape::circle;
    dirt.points = {glm::vec2(700.0F, -500.0F)};
    dirt.radius = 200.0F;
    dirt.op = StampOp::paint;
    dirt.channel = PaintChannel::dirt;
    dirt.value = 1.0F;
    return {pad, dirt};
}

// Height and dirt paint at terrain-local (x, z) of tile (0, 0).
struct Probe {
    float height = 0.0F;
    std::uint32_t paint = 0;
};
[[nodiscard]] Probe probe(const Heightmap& m, glm::vec2 local) {
    const float cell = m.metres_per_texel();
    const auto x = static_cast<std::int32_t>(std::lround((local.x + 0.5F * m.tile_size_m) / cell));
    const auto z = static_cast<std::int32_t>(std::lround((local.y + 0.5F * m.tile_size_m) / cell));
    Probe p;
    p.height = m.at(x, z);
    const std::size_t i = static_cast<std::size_t>(z) * m.resolution + static_cast<std::size_t>(x);
    if (m.paint.size() == m.heights.size()) p.paint = m.paint[i];
    return p;
}

TEST(VistaEdits, StampsApplyOnVistaTilesAndSurviveAShapeChange) {
    const std::vector<TerrainStamp> list = stamps();
    EditSync sync;
    (void)sync.sync(list, 1, {}); // the list, before any tile loads

    // A vista tile loads: the stamps apply on top of synthesis + erosion.
    Heightmap before = generate(vista(2600.0F));
    ASSERT_TRUE(before.valid());
    ASSERT_TRUE(before.fields.valid());
    const float raw = probe(before, glm::vec2(-400.0F, 300.0F)).height;
    EXPECT_FALSE(sync.prepare_tile({{0, 0}, &before}).empty());
    EXPECT_EQ(before.edit_revision, 1U);
    EXPECT_NEAR(probe(before, glm::vec2(-400.0F, 300.0F)).height, 500.0F, 0.01F);
    EXPECT_GT(std::abs(raw - 500.0F), 1.0F) << "the pad must actually change the ground";
    const std::uint32_t dirty = probe(before, glm::vec2(700.0F, -500.0F)).paint;
    EXPECT_NE(dirty, paint_default_texel);
    EXPECT_TRUE(before.fields.valid()) << "edits keep the vista field maps";

    // The shape changes (relief): the tile regenerates and is brought back
    // to the same edits.
    Heightmap after = generate(vista(1800.0F));
    ASSERT_TRUE(after.valid());
    EXPECT_FALSE(sync.prepare_tile({{0, 0}, &after}).empty());
    EXPECT_EQ(after.edit_revision, 1U);
    EXPECT_NEAR(probe(after, glm::vec2(-400.0F, 300.0F)).height, 500.0F, 0.01F);
    EXPECT_EQ(probe(after, glm::vec2(700.0F, -500.0F)).paint, dirty);
    // ...while the unedited ground did change shape.
    const glm::vec2 away(1500.0F, 1500.0F);
    EXPECT_GT(std::abs(probe(after, away).height - probe(before, away).height), 1.0F);
    // The generated ground under the edits is kept for recomputation.
    EXPECT_EQ(after.base_heights.size(), after.heights.size());
}

} // namespace
