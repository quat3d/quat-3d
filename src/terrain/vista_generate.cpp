// Vista tile generation on the CPU (ROADMAP R26.1; docs/terrain-synthesis.md):
// the refined base field on the tile plus a halo, grid erosion over the whole
// haloed domain, the crop with the seam band, and the field maps. The CPU
// reference of the GPU vista jobs (TerrainSynthPass).

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "engine/terrain/generator.hpp"
#include "engine/terrain/terrain_fields.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"
#include "noise.hpp"
#include "parallel_rows.hpp"
#include "vista_eval.hpp"

namespace engine::terrain {

namespace {

// Water depth of a full flow-map channel: log2(1 + depth / 1 cm) / 8.
constexpr float k_water_inv_unit = 100.0F; // 1 / 0.01 m
constexpr float k_water_inv_log_span = 0.125F;

} // namespace

Heightmap generate_vista(const TerrainParams& params, const WorldMap& world,
                         const std::atomic<bool>* cancel) {
    const auto cancelled = [cancel] {
        return cancel != nullptr && cancel->load(std::memory_order_relaxed);
    };
    if (cancelled() || !world.valid()) return {};
    const std::uint32_t res = std::max(params.resolution, 3U);
    const std::uint32_t halo = vista_halo(res);
    const std::uint32_t sim = res + 2 * halo;
    const auto ihalo = static_cast<std::int32_t>(halo);

    Heightmap map;
    map.resolution = res;
    map.tile_size_m = params.tile_size_m;
    const float cell = map.metres_per_texel();

    // 1. The refined base on the haloed domain (a pure function of the world
    // texel lattice, so the halo is exactly the neighbours' base).
    const detail::GradientNoise noise(noise_permutation(params.seed));
    TerrainParams lattice = params;
    lattice.resolution = res;
    const VistaShape shape = vista_shape(lattice, world);
    std::vector<float> base(static_cast<std::size_t>(sim) * sim);
    std::vector<float> drainage(static_cast<std::size_t>(res) * res);
    detail::parallel_rows(sim, [&](std::uint32_t zs) {
        for (std::uint32_t xs = 0; xs < sim; ++xs) {
            const glm::ivec2 local(static_cast<std::int32_t>(xs) - ihalo,
                                   static_cast<std::int32_t>(zs) - ihalo);
            const detail::VistaTexel t =
                detail::vista_height(noise, shape, world, world_texel(lattice, local));
            base[static_cast<std::size_t>(zs) * sim + xs] = t.height;
            if (local.x >= 0 && local.y >= 0 && local.x < static_cast<std::int32_t>(res) &&
                local.y < static_cast<std::int32_t>(res)) {
                drainage[static_cast<std::size_t>(local.y) * res +
                         static_cast<std::size_t>(local.x)] = t.drainage;
            }
        }
    });
    if (cancelled()) return {};

    // 2. Hydraulic + thermal erosion over the tile and its halo: channels
    // near the border see the terrain beyond it.
    std::vector<float> eroded = base;
    std::vector<float> water;
    if (params.grid.iterations > 0 &&
        !erode_grid(eroded, sim, cell, params.grid, cancel, &water)) {
        return {};
    }
    if (water.size() != eroded.size()) water.assign(eroded.size(), 0.0F);

    // 3. Crop with the seam band; outside the tile the fade is 0, so the
    // ring around it is the base field (the curvature stencil reads it).
    const auto final_at = [&](std::int32_t x, std::int32_t z) {
        const std::size_t i = static_cast<std::size_t>(z + ihalo) * sim +
                              static_cast<std::size_t>(x + ihalo);
        return base[i] + vista_seam_fade(x, z, res) * (eroded[i] - base[i]);
    };
    map.heights.resize(static_cast<std::size_t>(res) * res);
    map.fields.resolution = res;
    map.fields.texels.resize(static_cast<std::size_t>(res) * res * 4);
    const float inv_cell2 = 1.0F / (cell * cell);
    const float inv_dep = 1.0F / field_deposition_scale_m;
    const float inv_wear = 1.0F / field_wear_scale_m;
    const float inv_curv = 1.0F / field_curvature_scale;
    detail::parallel_rows(res, [&](std::uint32_t zu) {
        const auto z = static_cast<std::int32_t>(zu);
        for (std::int32_t x = 0; x < static_cast<std::int32_t>(res); ++x) {
            const std::size_t o = static_cast<std::size_t>(z) * res + static_cast<std::size_t>(x);
            const std::size_t si = static_cast<std::size_t>(z + ihalo) * sim +
                                   static_cast<std::size_t>(x + ihalo);
            const float fade = vista_seam_fade(x, z, res);
            const float h = final_at(x, z);
            map.heights[o] = h;
            const float change = h - base[si];
            const float lap = ((final_at(x - 1, z) + final_at(x + 1, z)) +
                               (final_at(x, z - 1) + final_at(x, z + 1)) - 4.0F * h) *
                              inv_cell2;
            const float wet = glm::clamp(std::log2(1.0F + water[si] * k_water_inv_unit) *
                                             k_water_inv_log_span,
                                         0.0F, 1.0F);
            std::uint16_t* t = &map.fields.texels[o * 4];
            t[0] = encode_unorm16(std::max(drainage[o], fade * wet));
            t[1] = encode_unorm16(std::max(change, 0.0F) * inv_dep);
            t[2] = encode_unorm16(std::max(-change, 0.0F) * inv_wear);
            t[3] = encode_unorm16(0.5F + 0.5F * glm::clamp(lap * inv_curv, -1.0F, 1.0F));
        }
    });

    map.min_height = std::numeric_limits<float>::max();
    map.max_height = std::numeric_limits<float>::lowest();
    for (const float v : map.heights) {
        map.min_height = std::min(map.min_height, v);
        map.max_height = std::max(map.max_height, v);
    }
    return map;
}

} // namespace engine::terrain
