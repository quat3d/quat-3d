// Vista tile synthesis (R27.1): determinism, thread-count independence,
// bit-identical seams, continuity across seams, relief and the field maps.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "engine/terrain/far_field.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/threads.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"

namespace {

using namespace engine::terrain;

[[nodiscard]] TerrainParams vista_params(glm::ivec2 tile = {0, 0}, std::uint32_t steps = 40) {
    TerrainParams p;
    p.synthesis = Synthesis::vista;
    p.erosion_model = ErosionModel::grid;
    p.resolution = 129;
    p.tile_size_m = 4096.0F;
    p.base_frequency = 3.0F;
    p.world_tile = tile;
    p.grid.iterations = steps;
    p.grid.relax_cycles = 1;
    p.grid.talus = 1.2F;
    p.vista.world_resolution = 129;
    p.vista.world_size_m = 32768.0F;
    p.vista.stream_power_steps = 200;
    return p;
}

[[nodiscard]] bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

struct ThreadsGuard {
    ~ThreadsGuard() { set_generator_threads(0); }
};

class VistaTile : public ::testing::Test {
protected:
    static const Heightmap& tile(glm::ivec2 c) {
        static Heightmap t00 = generate(vista_params({0, 0}));
        static Heightmap t10 = generate(vista_params({1, 0}));
        static Heightmap t01 = generate(vista_params({0, 1}));
        if (c == glm::ivec2(1, 0)) return t10;
        if (c == glm::ivec2(0, 1)) return t01;
        return t00;
    }
};

TEST_F(VistaTile, IsValidWithMountainRelief) {
    const Heightmap& m = tile({0, 0});
    ASSERT_TRUE(m.valid());
    ASSERT_TRUE(m.fields.valid());
    EXPECT_EQ(m.fields.resolution, m.resolution);
    const float relief = vista_params().vista.relief_m;
    EXPECT_GT(m.max_height - m.min_height, 0.1F * relief) << "implausibly flat for a range";
    EXPECT_GT(m.min_height, -0.3F * relief);
    EXPECT_LT(m.max_height, 1.3F * relief);
    for (const float h : m.heights) ASSERT_TRUE(std::isfinite(h));
}

TEST_F(VistaTile, SameParamsGiveTheSameBits) {
    const Heightmap again = generate(vista_params({0, 0}));
    EXPECT_TRUE(same_bits(again.heights, tile({0, 0}).heights));
    EXPECT_EQ(again.fields.texels, tile({0, 0}).fields.texels);
}

TEST_F(VistaTile, OneThreadAndManyThreadsAgreeBitForBit) {
    const ThreadsGuard guard;
    // The world map comes from the cache; rebuild it per thread count too.
    clear_world_map_cache();
    set_generator_threads(1);
    const Heightmap one = generate(vista_params({1, 0}));
    clear_world_map_cache();
    set_generator_threads(5);
    const Heightmap five = generate(vista_params({1, 0}));
    EXPECT_TRUE(same_bits(one.heights, five.heights));
    EXPECT_EQ(one.fields.texels, five.fields.texels);
    EXPECT_TRUE(same_bits(one.heights, tile({1, 0}).heights));
}

TEST_F(VistaTile, NeighboursShareBitIdenticalEdges) {
    const Heightmap& a = tile({0, 0});
    const Heightmap& east = tile({1, 0});
    const Heightmap& south = tile({0, 1});
    const auto last = static_cast<std::int32_t>(a.resolution) - 1;
    for (std::int32_t i = 0; i <= last; ++i) {
        ASSERT_EQ(a.at(last, i), east.at(0, i)) << "east seam, row " << i;
        ASSERT_EQ(a.at(i, last), south.at(i, 0)) << "south seam, column " << i;
        ASSERT_EQ(a.fields.at(last, i), east.fields.at(0, i)) << "east seam fields, row " << i;
        ASSERT_EQ(a.fields.at(i, last), south.fields.at(i, 0)) << "south seam fields, column " << i;
    }
}

TEST_F(VistaTile, NoCliffAcrossTheSeam) {
    // The second difference across the seam (one texel into each tile) is no
    // larger than what the interiors have: the border band's blend back to
    // the base field leaves no visible step or crease.
    const Heightmap& a = tile({0, 0});
    const Heightmap& b = tile({1, 0});
    const auto last = static_cast<std::int32_t>(a.resolution) - 1;
    std::vector<float> interior;
    for (std::int32_t z = 0; z <= last; ++z) {
        for (std::int32_t x = 1; x < last; ++x) {
            interior.push_back(std::abs(a.at(x - 1, z) - 2.0F * a.at(x, z) + a.at(x + 1, z)));
        }
    }
    std::sort(interior.begin(), interior.end());
    const float p99 = interior[interior.size() * 99 / 100];
    float worst = 0.0F;
    for (std::int32_t z = 0; z <= last; ++z) {
        worst = std::max(worst, std::abs(a.at(last - 1, z) - 2.0F * a.at(last, z) + b.at(1, z)));
    }
    EXPECT_LE(worst, p99) << "seam crease " << worst << " m vs interior p99 " << p99 << " m";
}

TEST_F(VistaTile, ErosionReachesTheBorders) {
    // The blocks erode the whole tile, borders included: no un-eroded band.
    TerrainParams p = vista_params({0, 0});
    p.grid.iterations = 0;
    p.grid.relax_cycles = 0;
    const Heightmap base = generate(p);
    const Heightmap& eroded = tile({0, 0});
    const auto last = static_cast<std::int32_t>(base.resolution) - 1;
    double border = 0.0;
    double all = 0.0;
    for (std::int32_t z = 0; z <= last; ++z) {
        for (std::int32_t x = 0; x <= last; ++x) {
            const double d = std::abs(base.at(x, z) - eroded.at(x, z));
            all += d;
            if (x == 0 || z == 0 || x == last || z == last) border += d;
        }
    }
    const double mean_all = all / static_cast<double>(base.heights.size());
    const double mean_border = border / static_cast<double>(4 * last);
    EXPECT_GT(mean_all, 0.05) << "erosion did nothing";
    EXPECT_GT(mean_border, 0.25 * mean_all) << "the border is barely eroded";
}

TEST_F(VistaTile, BlockWeightsAreAnExactPartitionAtTheEdges) {
    const VistaBlockLayout l = vista_block_layout(129);
    EXPECT_EQ(l.block_resolution % 2, 1U);
    EXPECT_EQ(vista_block_weight(0, l), 0.0F);
    EXPECT_EQ(vista_block_weight(-1, l), 0.0F);
    EXPECT_EQ(vista_block_weight(128, l), 1.0F);
    EXPECT_EQ(vista_block_weight(129, l), 1.0F);
    EXPECT_NEAR(vista_block_weight(64, l), 0.5F, 1e-6F);
    // The far block's weight reaches 0 `margin` texels inside its border.
    const auto far_edge = 128 - l.half;
    EXPECT_EQ(vista_block_weight(far_edge + static_cast<std::int32_t>(l.margin), l), 0.0F);
}

TEST_F(VistaTile, FieldsAreInRange) {
    const Heightmap& m = tile({0, 0});
    const auto last = static_cast<std::int32_t>(m.resolution) - 1;
    glm::vec4 top(0.0F);
    float convex = 1.0F;
    for (std::int32_t z = 0; z <= last; ++z) {
        for (std::int32_t x = 0; x <= last; ++x) top = glm::max(top, m.fields.at(x, z));
    }
    for (std::int32_t z = 0; z <= last; ++z) {
        for (std::int32_t x = 0; x <= last; ++x) convex = std::min(convex, m.fields.at(x, z).w);
    }
    EXPECT_GT(top.x, 0.3F) << "no drainage in the flow map";
    EXPECT_GT(top.y, 0.0F) << "no deposition";
    EXPECT_GT(top.z, 0.0F) << "no wear";
    EXPECT_GT(top.w, 0.5F) << "no concave texel";
    EXPECT_LT(convex, 0.5F) << "no convex texel";
}

TEST_F(VistaTile, FarFieldRegionMatchesTheUnerodedTile) {
    // On a tile's own lattice, the far-field region is that tile's pre-erosion
    // field minus the octaves the lattice cannot resolve.
    TerrainParams p = vista_params({1, 0}, /*steps*/ 0);
    p.grid.relax_cycles = 0;
    const Heightmap base = generate(p);
    const glm::vec2 origin(0.5F * p.tile_size_m, -0.5F * p.tile_size_m); // tile (1,0)'s corner
    const Heightmap region = generate_vista_region(p, origin, p.tile_size_m, p.resolution);
    ASSERT_TRUE(region.valid());
    double diff = 0.0;
    for (std::size_t i = 0; i < base.heights.size(); ++i) {
        diff += std::abs(base.heights[i] - region.heights[i]);
    }
    diff /= static_cast<double>(base.heights.size());
    EXPECT_LT(diff, 0.02 * p.vista.relief_m) << "mean |far - near| " << diff << " m";

    // A coarse lattice over a large area stays finite and within the relief.
    const Heightmap far = generate_vista_region(p, glm::vec2(-16000.0F), 32000.0F, 33);
    ASSERT_TRUE(far.valid());
    for (const float h : far.heights) {
        ASSERT_TRUE(std::isfinite(h));
        ASSERT_LT(h, 1.3F * p.vista.relief_m);
    }
    // The far field's default source (GeneratorFarField, through
    // generate_region) draws the vista field for vista terrains.
    const Heightmap via_region = generate_region(p, glm::vec2(-16000.0F), 32000.0F, 33);
    EXPECT_EQ(via_region.heights, far.heights);
    GeneratorFarField source;
    FarFieldRequest request;
    request.origin_m = glm::vec2(-16000.0F);
    request.extent_m = 32000.0F;
    request.resolution = 33;
    EXPECT_EQ(source.generate(p, request, make_cancel_token()).get().heights, far.heights);
    // Classic params have no far field from this path.
    EXPECT_FALSE(generate_vista_region(TerrainParams{}, glm::vec2(0.0F), 100.0F, 9).valid());
}

TEST_F(VistaTile, ShapeEqualityCoversTheVistaFields) {
    const TerrainParams a = vista_params();
    TerrainParams b = a;
    EXPECT_TRUE(same_shape(a, b));
    b.vista.relief_m += 1.0F;
    EXPECT_FALSE(same_shape(a, b));
    b = a;
    b.vista.ridge_sharpness = 0.9F;
    EXPECT_FALSE(same_shape(a, b));
    b = a;
    b.vista.world_seed += 1;
    EXPECT_FALSE(same_shape(a, b));
    b = a;
    b.synthesis = Synthesis::classic;
    EXPECT_FALSE(same_shape(a, b));
    // Classic tiles ignore the vista fields.
    TerrainParams c1;
    TerrainParams c2;
    c2.vista.relief_m = 1.0F;
    EXPECT_TRUE(same_shape(c1, c2));
}

} // namespace
