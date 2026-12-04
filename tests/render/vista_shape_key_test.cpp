// What the vista exactness guard keys its verdicts on (#444, #480): the inputs
// the vista kernels consume, so a request that changes one is probed again and
// one that only moves the tile or changes the erosion is not. And where the
// probe runs: at negative world coordinates, on the world map's edge.

#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "engine/renderer/terrain_gpu_tiles.hpp"
#include "engine/terrain/generator.hpp"

namespace {

namespace r = engine::renderer;
namespace t = engine::terrain;

[[nodiscard]] t::TerrainParams base() {
    t::TerrainParams p;
    p.synthesis = t::Synthesis::vista;
    p.erosion_model = t::ErosionModel::grid;
    p.resolution = 129;
    p.tile_size_m = 2000.0F;
    p.vista.world_resolution = 129;
    p.vista.world_size_m = 49152.0F;
    return p;
}

struct Change {
    const char*                          what;
    std::function<void(t::TerrainParams&)> apply;
};

// Every input vista_shape reads or the kernels take straight from the params:
// changing any of them must change the key.
TEST(VistaShapeKey, EveryKernelInputChangesTheKey) {
    const std::vector<Change> changes{
        {"seed", [](t::TerrainParams& p) { p.seed += 1; }},
        {"resolution", [](t::TerrainParams& p) { p.resolution = 257; }},
        {"tile_size_m", [](t::TerrainParams& p) { p.tile_size_m *= 2.0F; }},
        {"base_frequency", [](t::TerrainParams& p) { p.base_frequency += 0.5F; }},
        {"warp_strength", [](t::TerrainParams& p) { p.warp_strength += 0.05F; }},
        {"octaves", [](t::TerrainParams& p) { p.octaves -= 1; }},
        {"lacunarity", [](t::TerrainParams& p) { p.lacunarity += 0.1F; }},
        {"gain", [](t::TerrainParams& p) { p.gain += 0.05F; }},
        {"vista.world_seed", [](t::TerrainParams& p) { p.vista.world_seed += 1; }},
        {"vista.world_size_m", [](t::TerrainParams& p) { p.vista.world_size_m *= 2.0F; }},
        {"vista.world_resolution", [](t::TerrainParams& p) { p.vista.world_resolution = 257; }},
        {"vista.relief_m", [](t::TerrainParams& p) { p.vista.relief_m += 100.0F; }},
        {"vista.uplift", [](t::TerrainParams& p) { p.vista.uplift = 0.5F; }},
        {"vista.stream_power_steps", [](t::TerrainParams& p) { p.vista.stream_power_steps = 10; }},
        {"vista.stream_power_k", [](t::TerrainParams& p) { p.vista.stream_power_k += 0.5F; }},
        {"vista.ridge_sharpness", [](t::TerrainParams& p) { p.vista.ridge_sharpness = 0.1F; }},
        {"vista.detail", [](t::TerrainParams& p) { p.vista.detail += 0.1F; }},
        {"vista.gullies", [](t::TerrainParams& p) { p.vista.gullies = 0.0F; }},
    };
    const t::TerrainParams a = base();
    EXPECT_TRUE(r::same_vista_shape(a, a));
    for (const Change& c : changes) {
        t::TerrainParams b = a;
        c.apply(b);
        EXPECT_FALSE(r::same_vista_shape(a, b)) << c.what << " went unnoticed by the key";
        EXPECT_FALSE(r::same_vista_shape(b, a)) << c.what << " (reversed)";
    }
}

// Where the tile is and how it erodes do not reach the kernels' shape: one
// probe speaks for every tile of the shape, eroded or not.
TEST(VistaShapeKey, TheTilePositionAndTheErosionAreNotPartOfIt) {
    const t::TerrainParams a = base();
    const std::vector<Change> changes{
        {"world_tile", [](t::TerrainParams& p) { p.world_tile = {-7, 12}; }},
        {"height_m", [](t::TerrainParams& p) { p.height_m += 10.0F; }},
        {"grid.iterations", [](t::TerrainParams& p) { p.grid.iterations = 0; }},
        {"grid.relax_cycles", [](t::TerrainParams& p) { p.grid.relax_cycles = 0; }},
        {"grid.talus", [](t::TerrainParams& p) { p.grid.talus += 0.1F; }},
        {"erosion_droplets", [](t::TerrainParams& p) { p.erosion_droplets += 1; }},
    };
    for (const Change& c : changes) {
        t::TerrainParams b = a;
        c.apply(b);
        EXPECT_TRUE(r::same_vista_shape(a, b)) << c.what << " split the key";
    }
}

// The probe tile: negative world coordinates on both axes, centred on the
// world map's edge (so some of its texels read the map, some its clamped
// border), the base of the tile, and of the same shape as the request.
TEST(VistaShapeKey, TheProbeRunsAtANegativeTileOnTheWorldEdge) {
    t::TerrainParams p = base();
    p.world_tile = {3, 5}; // the first request is somewhere else
    const t::TerrainParams probe = r::vista_probe_params(p);
    EXPECT_LT(probe.world_tile.x, 0);
    EXPECT_LT(probe.world_tile.y, 0);
    EXPECT_EQ(probe.world_tile.x, probe.world_tile.y);
    const float centre_m = static_cast<float>(probe.world_tile.x) * p.tile_size_m;
    const float edge_m = -0.5F * p.vista.world_size_m;
    EXPECT_LE(std::fabs(centre_m - edge_m), 0.5F * p.tile_size_m)
        << "the tile's centre is within half a tile of the world's edge";
    EXPECT_EQ(probe.grid.iterations, 0U);
    EXPECT_EQ(probe.grid.relax_cycles, 0U);
    EXPECT_TRUE(r::same_vista_shape(probe, p));

    // A tile larger than the world: still a negative tile.
    t::TerrainParams big = base();
    big.tile_size_m = 100000.0F;
    const t::TerrainParams big_probe = r::vista_probe_params(big);
    EXPECT_EQ(big_probe.world_tile, (glm::ivec2{-1, -1}));
}

} // namespace
