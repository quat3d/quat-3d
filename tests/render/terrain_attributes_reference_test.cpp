// CPU mirror of the per-tile attribute bake with neighbour aprons (review of
// #150): tiles cut from one field, each baked with its loaded neighbours,
// reproduce the whole-field bake over their texels and agree exactly on the
// edges they share. GpuTerrainMaterial.AttributeBakeIsSeamlessAcrossTiles
// checks the GPU path against the same reference.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/terrain_material_gpu.hpp"

namespace {

namespace r = engine::renderer;

constexpr std::uint32_t k_res = 33;
constexpr std::uint32_t k_tiles = 3; // 3 x 3: the centre tile has all 8 neighbours
constexpr std::uint32_t k_big = k_tiles * (k_res - 1) + 1;
constexpr float k_mpt = 2.0F;
constexpr std::uint32_t k_sweeps = 16;

float field(std::uint32_t x, std::uint32_t z) {
    const float fx = static_cast<float>(x);
    const float fz = static_cast<float>(z);
    return 0.3F * fz + 5.0F * std::sin(fx * 0.11F) * std::cos(fz * 0.09F) +
           std::abs(fx - 48.0F - 8.0F * std::sin(fz * 0.07F)) * 0.5F;
}

struct Fixture {
    std::vector<float>                    whole;
    std::vector<std::vector<float>>       tiles; // row-major, k_tiles²
    std::vector<std::vector<glm::vec2>>   baked;
    std::vector<glm::vec2>                reference;

    Fixture() {
        whole.resize(static_cast<std::size_t>(k_big) * k_big);
        for (std::uint32_t z = 0; z < k_big; ++z) {
            for (std::uint32_t x = 0; x < k_big; ++x) whole[z * k_big + x] = field(x, z);
        }
        reference = r::terrain_attributes_reference(whole, k_big, k_mpt, k_sweeps);
        for (std::uint32_t tz = 0; tz < k_tiles; ++tz) {
            for (std::uint32_t tx = 0; tx < k_tiles; ++tx) {
                std::vector<float> h(static_cast<std::size_t>(k_res) * k_res);
                for (std::uint32_t z = 0; z < k_res; ++z) {
                    for (std::uint32_t x = 0; x < k_res; ++x) {
                        h[z * k_res + x] =
                            whole[(tz * (k_res - 1) + z) * k_big + tx * (k_res - 1) + x];
                    }
                }
                tiles.push_back(std::move(h));
            }
        }
        for (int tz = 0; tz < static_cast<int>(k_tiles); ++tz) {
            for (int tx = 0; tx < static_cast<int>(k_tiles); ++tx) {
                r::TerrainTileHeights n{};
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int x = tx + dx;
                        const int z = tz + dz;
                        if (x < 0 || z < 0 || x >= static_cast<int>(k_tiles) ||
                            z >= static_cast<int>(k_tiles)) {
                            continue;
                        }
                        n[static_cast<std::size_t>((dz + 1) * 3 + dx + 1)] =
                            tiles[static_cast<std::size_t>(z) * k_tiles + static_cast<std::size_t>(x)];
                    }
                }
                baked.push_back(r::terrain_attributes_reference_tile(n, k_res, k_mpt, k_sweeps));
            }
        }
    }

    [[nodiscard]] glm::vec2 tile_at(std::uint32_t tx, std::uint32_t tz, std::uint32_t x,
                                    std::uint32_t z) const {
        return baked[tz * k_tiles + tx][z * k_res + x];
    }
};

} // namespace

TEST(TerrainAttributesReference, TilesReproduceTheWholeFieldBake) {
    const Fixture f;
    float worst = 0.0F;
    for (std::uint32_t tz = 0; tz < k_tiles; ++tz) {
        for (std::uint32_t tx = 0; tx < k_tiles; ++tx) {
            for (std::uint32_t z = 0; z < k_res; ++z) {
                for (std::uint32_t x = 0; x < k_res; ++x) {
                    const glm::vec2 t = f.tile_at(tx, tz, x, z);
                    const glm::vec2 w =
                        f.reference[(tz * (k_res - 1) + z) * k_big + tx * (k_res - 1) + x];
                    worst = std::max({worst, std::abs(t.x - w.x), std::abs(t.y - w.y)});
                }
            }
        }
    }
    EXPECT_LE(worst, 1e-5F);
}

TEST(TerrainAttributesReference, AdjacentTilesAgreeOnSharedEdges) {
    const Fixture f;
    int mismatched = 0;
    for (std::uint32_t tz = 0; tz < k_tiles; ++tz) {
        for (std::uint32_t tx = 0; tx < k_tiles; ++tx) {
            for (std::uint32_t i = 0; i < k_res; ++i) {
                if (tx + 1 < k_tiles) {
                    mismatched += f.tile_at(tx, tz, k_res - 1, i) != f.tile_at(tx + 1, tz, 0, i);
                }
                if (tz + 1 < k_tiles) {
                    mismatched += f.tile_at(tx, tz, i, k_res - 1) != f.tile_at(tx, tz + 1, i, 0);
                }
            }
        }
    }
    EXPECT_EQ(mismatched, 0);
}

TEST(TerrainAttributesReference, AloneEqualsTheSingleTileReference) {
    const Fixture f;
    r::TerrainTileHeights alone{};
    alone[4] = f.tiles[4];
    EXPECT_EQ(r::terrain_attributes_reference_tile(alone, k_res, k_mpt, k_sweeps),
              r::terrain_attributes_reference(f.tiles[4], k_res, k_mpt, k_sweeps));
    // A tile baked alone disagrees with its neighbour somewhere on the shared
    // edge: the seam the apron removes.
    r::TerrainTileHeights east{};
    east[4] = f.tiles[5];
    const auto a = r::terrain_attributes_reference_tile(alone, k_res, k_mpt, k_sweeps);
    const auto b = r::terrain_attributes_reference_tile(east, k_res, k_mpt, k_sweeps);
    int differ = 0;
    for (std::uint32_t i = 0; i < k_res; ++i) {
        differ += a[i * k_res + k_res - 1] != b[i * k_res];
    }
    EXPECT_GT(differ, 0);
}
