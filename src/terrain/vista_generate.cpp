// Vista tile generation on the CPU (ROADMAP R27.1; docs/terrain-synthesis.md):
// the tile is the partition-of-unity blend of the 4 eroded blocks centred on
// its corners (vista_synth.hpp "Erosion blocks"), plus the field maps. The
// CPU reference of the GPU vista jobs (TerrainSynthPass).

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "engine/terrain/generator.hpp"
#include "engine/terrain/terrain_fields.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"
#include "noise.hpp"
#include "parallel_rows.hpp"
#include "vista_blocks.hpp"
#include "vista_eval.hpp"

namespace engine::terrain {

namespace {

// Water depth of a full flow-map channel: log2(1 + depth / 1 cm) / 8.
constexpr float k_water_inv_unit = 100.0F; // 1 / 0.01 m
constexpr float k_water_inv_log_span = 0.125F;

// The 4 corner blocks of a tile, in the fixed order (0,0), (1,0), (0,1),
// (1,1) — the blend sums them in this order on every tile.
struct Corners {
    std::array<std::shared_ptr<const detail::ErosionBlock>, 4> blocks;
    VistaBlockLayout                                           layout{};

    // Blend of field `f` (a member pointer) at tile texel (x, z), which may
    // lie one texel outside the tile. A block is read only where its weight
    // is non-zero: the margin guarantees it covers those texels, and it does
    // not cover the far side of the tile (adding a skipped 0 x E term would
    // change nothing anyway, so neighbours still get the same bits).
    [[nodiscard]] float blend(std::vector<float> detail::ErosionBlock::*f, std::int32_t x,
                              std::int32_t z) const {
        const float sx = vista_block_weight(x, layout);
        const float sz = vista_block_weight(z, layout);
        const std::array<float, 4> w{(1.0F - sx) * (1.0F - sz), sx * (1.0F - sz),
                                     (1.0F - sx) * sz, sx * sz};
        const auto last = static_cast<std::int32_t>(layout.tile_resolution) - 1;
        float sum = 0.0F;
        for (std::size_t b = 0; b < 4; ++b) {
            if (w[b] == 0.0F) continue;
            const auto cx = static_cast<std::int32_t>(b & 1U);
            const auto cz = static_cast<std::int32_t>(b >> 1U);
            const auto bx = static_cast<std::size_t>(x - cx * last + layout.half);
            const auto bz = static_cast<std::size_t>(z - cz * last + layout.half);
            sum += ((*blocks[b]).*f)[bz * layout.block_resolution + bx] * w[b];
        }
        return sum;
    }
};

} // namespace

Heightmap generate_vista(const TerrainParams& params, const std::shared_ptr<const WorldMap>& world,
                         const std::atomic<bool>* cancel) {
    const auto cancelled = [cancel] {
        return cancel != nullptr && cancel->load(std::memory_order_relaxed);
    };
    if (cancelled() || !world || !world->valid()) return {};
    TerrainParams p = params;
    p.resolution = std::max(params.resolution, 3U);
    const std::uint32_t res = p.resolution;

    Corners corners;
    corners.layout = vista_block_layout(res);
    for (std::size_t b = 0; b < 4; ++b) {
        const glm::ivec2 corner(static_cast<std::int32_t>(b & 1U), static_cast<std::int32_t>(b >> 1U));
        corners.blocks[b] = detail::vista_block(p, world, vista_block_centre(p, corner), cancel);
        if (!corners.blocks[b]) return {};
    }

    Heightmap map;
    map.resolution = res;
    map.tile_size_m = p.tile_size_m;
    const float cell = map.metres_per_texel();
    map.heights.resize(static_cast<std::size_t>(res) * res);
    map.fields.resolution = res;
    map.fields.texels.resize(static_cast<std::size_t>(res) * res * 4);

    const detail::GradientNoise noise(noise_permutation(p.seed));
    const VistaShape shape = vista_shape(p, *world);
    const float inv_cell2 = 1.0F / (cell * cell);
    const float inv_dep = 1.0F / field_deposition_scale_m;
    const float inv_wear = 1.0F / field_wear_scale_m;
    const float inv_curv = 1.0F / field_curvature_scale;
    const auto eroded = [&](std::int32_t x, std::int32_t z) {
        return corners.blend(&detail::ErosionBlock::eroded, x, z);
    };
    detail::parallel_rows(res, [&](std::uint32_t zu) {
        const auto z = static_cast<std::int32_t>(zu);
        for (std::int32_t x = 0; x < static_cast<std::int32_t>(res); ++x) {
            const std::size_t o = static_cast<std::size_t>(z) * res + static_cast<std::size_t>(x);
            const float h = eroded(x, z);
            map.heights[o] = h;
            // The pre-erosion field is the same pure function the blocks
            // started from, so erosion's change is exact on every tile.
            const detail::VistaTexel t =
                detail::vista_height(noise, shape, *world, world_texel(p, glm::ivec2(x, z)));
            const float change = h - t.height;
            const float lap = ((eroded(x - 1, z) + eroded(x + 1, z)) +
                               (eroded(x, z - 1) + eroded(x, z + 1)) - 4.0F * h) *
                              inv_cell2;
            const float water = corners.blend(&detail::ErosionBlock::water, x, z);
            const float wet = glm::clamp(std::log2(1.0F + water * k_water_inv_unit) *
                                             k_water_inv_log_span,
                                         0.0F, 1.0F);
            std::uint16_t* f = &map.fields.texels[o * 4];
            f[0] = encode_unorm16(std::max(t.drainage, wet));
            f[1] = encode_unorm16(std::max(change, 0.0F) * inv_dep);
            f[2] = encode_unorm16(std::max(-change, 0.0F) * inv_wear);
            f[3] = encode_unorm16(0.5F + 0.5F * glm::clamp(lap * inv_curv, -1.0F, 1.0F));
        }
    });
    if (cancelled()) return {};

    map.min_height = std::numeric_limits<float>::max();
    map.max_height = std::numeric_limits<float>::lowest();
    for (const float v : map.heights) {
        map.min_height = std::min(map.min_height, v);
        map.max_height = std::max(map.max_height, v);
    }
    return map;
}

Heightmap generate_vista_region(const TerrainParams& params, glm::vec2 origin_m, float extent_m,
                                std::uint32_t resolution, const std::atomic<bool>* cancel) {
    if (params.synthesis != Synthesis::vista || resolution < 2 || !(extent_m > 0.0F)) return {};
    const std::shared_ptr<const WorldMap> world = world_map_for(params.vista, cancel);
    if (!world) return {};
    TerrainParams p = params;
    p.resolution = std::max(params.resolution, 3U);
    VistaShape shape = vista_shape(p, *world);
    const float step = extent_m / static_cast<float>(resolution - 1);
    shape.min_wavelength_m = 2.0F * step; // Nyquist on the request lattice
    const float inv_cell = 1.0F / shape.cell_m;
    const detail::GradientNoise noise(noise_permutation(p.seed));

    Heightmap map;
    map.resolution = resolution;
    map.tile_size_m = extent_m;
    map.heights.resize(static_cast<std::size_t>(resolution) * resolution);
    detail::parallel_rows(resolution, [&](std::uint32_t z) {
        for (std::uint32_t x = 0; x < resolution; ++x) {
            const glm::vec2 local = origin_m + glm::vec2(static_cast<float>(x) * step,
                                                         static_cast<float>(z) * step);
            const glm::vec2 gf = (local - shape.origin_m) * inv_cell;
            map.heights[static_cast<std::size_t>(z) * resolution + x] =
                detail::vista_height_at(noise, shape, *world, gf, local).height;
        }
    });
    if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return {};
    map.min_height = std::numeric_limits<float>::max();
    map.max_height = std::numeric_limits<float>::lowest();
    for (const float v : map.heights) {
        map.min_height = std::min(map.min_height, v);
        map.max_height = std::max(map.max_height, v);
    }
    return map;
}

} // namespace engine::terrain
