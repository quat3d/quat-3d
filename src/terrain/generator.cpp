#include "engine/terrain/generator.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include <utility>
#include <vector>

#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"
#include "noise.hpp"
#include "parallel_rows.hpp"
#include "engine/core/profile.hpp"

namespace engine::terrain {

namespace {

using detail::fbm;
using detail::GradientNoise;
using detail::Pcg32;

// Ridged FBM in [0, 1]: sharp crests, the classic mountain profile.
[[nodiscard]] float ridged_fbm(const GradientNoise& noise, glm::vec2 p, int octaves,
                               float lacunarity, float gain) {
    float value = 0.0F;
    float amplitude = 0.5F;
    float total = 0.0F;
    float weight = 1.0F;
    for (int i = 0; i < octaves; ++i) {
        float n = 1.0F - std::abs(noise.sample(p));
        n *= n * weight;
        weight = glm::clamp(n * 2.0F, 0.0F, 1.0F); // crests spawn finer crests
        value += amplitude * n;
        total += amplitude;
        p *= lacunarity;
        amplitude *= gain;
    }
    return value / total;
}

// One texel of the composed height field, normalised [0, 1]. `p` is the
// noise-space position of a texel on the world texel lattice (world_texel),
// so neighbouring tiles from the same seed evaluate their shared edge at
// identical positions.
//
// assets/shaders/lib/terrain_noise.slang mirrors this function and the noise
// above operation for operation (same association order, glm's mix and
// smoothstep formulas) — keep them in sync; GpuTerrainSynth tests compare.
[[nodiscard]] float compose_height(const GradientNoise& noise, glm::vec2 p,
                                   const TerrainParams& tp) {
    // iq domain warp: offset the sample position by another FBM pair.
    const float wx = fbm(noise, p + glm::vec2(5.2F, 1.3F), 4, tp.lacunarity, tp.gain);
    const float wz = fbm(noise, p + glm::vec2(9.7F, 8.3F), 4, tp.lacunarity, tp.gain);
    const glm::vec2 warped =
        p + tp.warp_strength * tp.base_frequency * glm::vec2(wx, wz);

    // Low-frequency continental mask decides where mountains rise.
    const float continent =
        glm::smoothstep(-0.20F, 0.45F, fbm(noise, warped * 0.35F, 4, tp.lacunarity, tp.gain));

    const float plains = 0.5F + 0.5F * fbm(noise, warped, tp.octaves, tp.lacunarity, tp.gain);
    const float mountains = ridged_fbm(noise, warped * 1.7F, tp.octaves, tp.lacunarity, tp.gain);

    // Plains stay gentle (compressed), mountains use the full range.
    const float h = glm::mix(0.18F + 0.22F * plains, 0.25F + 0.75F * mountains, continent);
    return glm::clamp(h, 0.0F, 1.0F);
}

// --------------------------------------------------------------------------
// Hydraulic erosion — particle droplets (Beyer). Serial by design: droplets
// mutate the shared field, and a fixed order keeps the result deterministic.
// --------------------------------------------------------------------------
// Returns false when `cancel` stopped it (checked every 1024 droplets).
bool erode(std::vector<float>& h, std::uint32_t res, const TerrainParams& tp,
           const std::atomic<bool>* cancel) {
    if (tp.erosion_droplets == 0) return true;
    const auto at = [&](std::int32_t x, std::int32_t z) -> float& {
        return h[static_cast<std::size_t>(z) * res + static_cast<std::size_t>(x)];
    };
    // Droplets vary per world tile but stay fully deterministic.
    const auto tile_mix = static_cast<std::uint64_t>(
                              static_cast<std::uint32_t>(tp.world_tile.x) * 73856093U ^
                              static_cast<std::uint32_t>(tp.world_tile.y) * 19349663U)
                          << 32;
    Pcg32 rng((static_cast<std::uint64_t>(tp.seed) ^ tile_mix) * 0x9e3779b97f4a7c15ULL + 1);
    const auto fres = static_cast<float>(res);

    // Erosion is tile-local, so it must not touch the borders: edges stay pure
    // FBM and therefore match the neighbouring tile exactly (streaming seams).
    // The fade is applied to the deposited/eroded amounts (conserving mass) and
    // must reach zero a full brush radius before the edge — the erode brush
    // spreads 3 cells around the droplet and would otherwise leak onto border
    // texels from inside the band.
    const float fade_band = glm::max(fres * 0.05F, 4.0F);
    const auto edge_fade = [&](glm::vec2 p) {
        const float d = glm::min(glm::min(p.x, p.y),
                                 glm::min(fres - 1.0F - p.x, fres - 1.0F - p.y)) -
                        4.0F;
        return glm::clamp(d / fade_band, 0.0F, 1.0F);
    };

    for (std::uint32_t d = 0; d < tp.erosion_droplets; ++d) {
        if ((d & 1023U) == 0 && cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
            return false;
        }
        glm::vec2 pos(rng.next_float() * (fres - 2.0F), rng.next_float() * (fres - 2.0F));
        glm::vec2 dir(0.0F);
        float speed = 1.0F;
        float water = 1.0F;
        float sediment = 0.0F;

        for (std::uint32_t life = 0; life < tp.droplet_lifetime; ++life) {
            const auto xi = static_cast<std::int32_t>(pos.x);
            const auto zi = static_cast<std::int32_t>(pos.y);
            if (xi < 0 || zi < 0 || xi >= static_cast<std::int32_t>(res) - 1 ||
                zi >= static_cast<std::int32_t>(res) - 1) {
                break;
            }
            const float fx = pos.x - static_cast<float>(xi);
            const float fz = pos.y - static_cast<float>(zi);

            // Bilinear height + gradient of the current cell.
            const float h00 = at(xi, zi);
            const float h10 = at(xi + 1, zi);
            const float h01 = at(xi, zi + 1);
            const float h11 = at(xi + 1, zi + 1);
            const glm::vec2 grad((h10 - h00) * (1.0F - fz) + (h11 - h01) * fz,
                                 (h01 - h00) * (1.0F - fx) + (h11 - h10) * fx);
            const float height =
                glm::mix(glm::mix(h00, h10, fx), glm::mix(h01, h11, fx), fz);

            dir = dir * tp.erosion_inertia - grad * (1.0F - tp.erosion_inertia);
            const float len = glm::length(dir);
            if (len < 1e-7F) break; // flat: the droplet dies in a puddle
            dir /= len;
            pos += dir;

            const auto nxi = static_cast<std::int32_t>(pos.x);
            const auto nzi = static_cast<std::int32_t>(pos.y);
            if (nxi < 0 || nzi < 0 || nxi >= static_cast<std::int32_t>(res) - 1 ||
                nzi >= static_cast<std::int32_t>(res) - 1) {
                break;
            }
            const float nfx = pos.x - static_cast<float>(nxi);
            const float nfz = pos.y - static_cast<float>(nzi);
            const float new_height =
                glm::mix(glm::mix(at(nxi, nzi), at(nxi + 1, nzi), nfx),
                         glm::mix(at(nxi, nzi + 1), at(nxi + 1, nzi + 1), nfx), nfz);
            const float delta = new_height - height;

            const float capacity =
                glm::max(-delta, 0.01F) * speed * water * tp.erosion_capacity;
            const float fade = edge_fade(pos);
            if (sediment > capacity || delta > 0.0F) {
                // Deposit: fill the pit when moving uphill, else drop the excess.
                const float deposit = (delta > 0.0F
                                           ? glm::min(delta, sediment)
                                           : (sediment - capacity) * tp.erosion_deposit_rate) *
                                      fade;
                sediment -= deposit;
                at(xi, zi) += deposit * (1.0F - fx) * (1.0F - fz);
                at(xi + 1, zi) += deposit * fx * (1.0F - fz);
                at(xi, zi + 1) += deposit * (1.0F - fx) * fz;
                at(xi + 1, zi + 1) += deposit * fx * fz;
            } else {
                // Erode over a soft brush around the droplet (never deeper than
                // the drop). Single-texel erosion carves spike pits that ADD
                // high-frequency noise; the brush is what makes droplets carve
                // smooth gullies (Beyer).
                const float amount =
                    glm::min((capacity - sediment) * tp.erosion_erode_rate, -delta) * fade;
                sediment += amount;
                constexpr std::int32_t radius = 3;
                float weight_total = 0.0F;
                std::array<float, (2 * radius + 1) * (2 * radius + 1)> weights{};
                std::size_t wi = 0;
                for (std::int32_t bz = -radius; bz <= radius; ++bz) {
                    for (std::int32_t bx = -radius; bx <= radius; ++bx, ++wi) {
                        const std::int32_t cx = xi + bx;
                        const std::int32_t cz = zi + bz;
                        if (cx < 0 || cz < 0 || cx >= static_cast<std::int32_t>(res) ||
                            cz >= static_cast<std::int32_t>(res)) {
                            continue;
                        }
                        const float dist = std::sqrt(static_cast<float>(bx * bx + bz * bz));
                        const float wgt = glm::max(0.0F, static_cast<float>(radius) - dist);
                        weights[wi] = wgt;
                        weight_total += wgt;
                    }
                }
                wi = 0;
                for (std::int32_t bz = -radius; bz <= radius; ++bz) {
                    for (std::int32_t bx = -radius; bx <= radius; ++bx, ++wi) {
                        if (weights[wi] <= 0.0F) continue;
                        at(xi + bx, zi + bz) -= amount * weights[wi] / weight_total;
                    }
                }
            }

            speed = std::sqrt(glm::max(speed * speed + delta * -9.81F * 0.01F, 0.0F));
            water *= 1.0F - tp.erosion_evaporate;
            if (water < 0.01F) break;
        }
    }
    return true;
}

} // namespace

bool grid_erosion_within_limits(const TerrainParams& params) {
    if ((params.erosion_model != ErosionModel::grid && params.synthesis != Synthesis::vista) ||
        params.grid.iterations == 0) {
        return true;
    }
    // Vista erodes the corner blocks, which are larger than the tile.
    const std::uint32_t res = params.synthesis == Synthesis::vista
                                  ? vista_block_layout(params.resolution).block_resolution
                                  : params.resolution;
    const std::uint64_t texels = static_cast<std::uint64_t>(res) * res;
    return res <= max_grid_erosion_resolution &&
           params.grid.iterations <= max_grid_erosion_steps &&
           texels * params.grid.iterations <= max_grid_erosion_texel_steps;
}

bool erosion_enabled(const TerrainParams& params) {
    if (params.synthesis == Synthesis::vista) return params.grid.iterations > 0;
    return params.erosion_model == ErosionModel::grid ? params.grid.iterations > 0
                                                      : params.erosion_droplets > 0;
}

// same_shape lists every field by hand: a new parameter must be added there
// too (or a shape edit would silently skip regeneration). These sizes trip
// when the structs change.
static_assert(sizeof(GridErosionParams) == 48, "GridErosionParams changed: update same_shape");
static_assert(sizeof(VistaParams) == 40, "VistaParams changed: update same_shape");
static_assert(sizeof(TerrainParams) == 168, "TerrainParams changed: update same_shape");

// Vista fields that shape a tile: the world's, plus the refinement.
[[nodiscard]] static bool same_vista(const VistaParams& a, const VistaParams& b) {
    return same_world(a, b) && a.ridge_sharpness == b.ridge_sharpness && a.detail == b.detail &&
           a.gullies == b.gullies;
}

bool same_shape(const TerrainParams& a, const TerrainParams& b) {
    const GridErosionParams& ga = a.grid;
    const GridErosionParams& gb = b.grid;
    return a.seed == b.seed && a.resolution == b.resolution && a.tile_size_m == b.tile_size_m &&
           a.height_m == b.height_m && a.octaves == b.octaves && a.lacunarity == b.lacunarity &&
           a.gain == b.gain && a.base_frequency == b.base_frequency &&
           a.warp_strength == b.warp_strength && a.erosion_model == b.erosion_model &&
           a.erosion_droplets == b.erosion_droplets && a.droplet_lifetime == b.droplet_lifetime &&
           a.erosion_inertia == b.erosion_inertia && a.erosion_capacity == b.erosion_capacity &&
           a.erosion_deposit_rate == b.erosion_deposit_rate &&
           a.erosion_erode_rate == b.erosion_erode_rate &&
           a.erosion_evaporate == b.erosion_evaporate && ga.iterations == gb.iterations &&
           ga.time_step == gb.time_step && ga.rain == gb.rain && ga.capacity == gb.capacity &&
           ga.erode_rate == gb.erode_rate && ga.deposit_rate == gb.deposit_rate &&
           ga.evaporate == gb.evaporate && ga.min_tilt == gb.min_tilt &&
           ga.max_depth == gb.max_depth && ga.talus == gb.talus &&
           ga.thermal_rate == gb.thermal_rate && ga.relax_cycles == gb.relax_cycles &&
           a.synthesis == b.synthesis &&
           (a.synthesis != Synthesis::vista || same_vista(a.vista, b.vista));
}

std::array<std::uint8_t, 256> noise_permutation(std::uint32_t seed) {
    std::array<std::uint8_t, 256> perm{};
    std::iota(perm.begin(), perm.end(), std::uint8_t{0});
    Pcg32 rng(seed);
    for (int i = 255; i > 0; --i) {
        const int j = static_cast<int>(rng.next() % static_cast<std::uint32_t>(i + 1));
        std::swap(perm[static_cast<std::size_t>(i)], perm[static_cast<std::size_t>(j)]);
    }
    return perm;
}

float noise_texel_scale(const TerrainParams& params) {
    const std::uint32_t res = glm::max(params.resolution, 2U);
    return params.base_frequency / static_cast<float>(res - 1);
}

glm::ivec2 world_texel(const TerrainParams& params, glm::ivec2 local) {
    const auto span = static_cast<std::int32_t>(glm::max(params.resolution, 2U) - 1);
    return params.world_tile * span + local;
}

float grid_erosion_fade(std::uint32_t x, std::uint32_t z, std::uint32_t resolution) {
    // Same band as the droplet fade: zero for the 4 outermost texels, then a
    // ramp over 5% of the tile (at least 4 texels).
    const auto last = static_cast<std::int32_t>(resolution) - 1;
    const auto xi = static_cast<std::int32_t>(x);
    const auto zi = static_cast<std::int32_t>(z);
    const std::int32_t edge = glm::min(glm::min(xi, zi), glm::min(last - xi, last - zi)) - 4;
    const float band = glm::max(static_cast<float>(resolution) * 0.05F, 4.0F);
    return glm::clamp(static_cast<float>(edge) / band, 0.0F, 1.0F);
}

Heightmap generate(const TerrainParams& params, const std::atomic<bool>* cancel) {
    const auto cancelled = [cancel] {
        return cancel != nullptr && cancel->load(std::memory_order_relaxed);
    };
    if (cancelled()) return {}; // given up before it started (#78)
    if (params.synthesis == Synthesis::vista) {
        const std::shared_ptr<const WorldMap> world = world_map_for(params.vista, cancel);
        if (!world) return {};
        return generate_vista(params, world, cancel);
    }
    Heightmap map;
    map.resolution = glm::max(params.resolution, 2U);
    map.tile_size_m = params.tile_size_m;
    map.heights.resize(static_cast<std::size_t>(map.resolution) * map.resolution);

    const GradientNoise noise(noise_permutation(params.seed));
    const std::uint32_t res = map.resolution;
    const float scale = noise_texel_scale(params);

    // FBM is per-texel independent — split rows across the hardware threads.
    detail::parallel_rows(res, [&](std::uint32_t z) {
        for (std::uint32_t x = 0; x < res; ++x) {
            const glm::ivec2 g = world_texel(
                params, glm::ivec2(static_cast<std::int32_t>(x), static_cast<std::int32_t>(z)));
            const glm::vec2 p(static_cast<float>(g.x) * scale, static_cast<float>(g.y) * scale);
            map.heights[static_cast<std::size_t>(z) * res + x] = compose_height(noise, p, params);
        }
    });
    if (cancelled()) return {};

    if (params.erosion_model == ErosionModel::droplets) {
        // Droplets run on the normalised field (parameters are resolution-relative).
        if (!erode(map.heights, res, params, cancel)) return {};
        for (float& v : map.heights) v *= params.height_m;
    } else {
        for (float& v : map.heights) v *= params.height_m;
        if (params.grid.iterations > 0) {
            std::vector<float> eroded = map.heights;
            if (!erode_grid(eroded, res, map.metres_per_texel(), params.grid, cancel)) {
                return {};
            }
            // Tile-local erosion fades out before the border (streaming seams).
            detail::parallel_rows(res, [&](std::uint32_t z) {
                for (std::uint32_t x = 0; x < res; ++x) {
                    const float fade = grid_erosion_fade(x, z, res);
                    if (fade <= 0.0F) continue;
                    const std::size_t i = static_cast<std::size_t>(z) * res + x;
                    map.heights[i] += fade * (eroded[i] - map.heights[i]);
                }
            });
        }
    }

    // Track the range.
    map.min_height = std::numeric_limits<float>::max();
    map.max_height = std::numeric_limits<float>::lowest();
    for (const float v : map.heights) {
        map.min_height = glm::min(map.min_height, v);
        map.max_height = glm::max(map.max_height, v);
    }
    return map;
}

Heightmap generate_region(const TerrainParams& params, glm::vec2 origin_m, float extent_m,
                          std::uint32_t resolution, const std::atomic<bool>* cancel) {
    if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return {};
    // Vista worlds: the world pass + refinement, band-limited (R27.1).
    if (params.synthesis == Synthesis::vista) {
        return generate_vista_region(params, origin_m, extent_m, resolution, cancel);
    }
    Heightmap map;
    map.resolution = glm::max(resolution, 2U);
    map.tile_size_m = extent_m;
    map.heights.resize(static_cast<std::size_t>(map.resolution) * map.resolution);
    const GradientNoise noise(noise_permutation(params.seed));
    // Noise position of a point: base_frequency periods per tile, measured
    // from tile (0,0)'s minimum corner (half a tile off the anchor).
    const float per_m = params.base_frequency / glm::max(params.tile_size_m, 1e-3F);
    const float half_tile = 0.5F * params.tile_size_m;
    const float spacing = extent_m / static_cast<float>(map.resolution - 1);
    const std::uint32_t res = map.resolution;
    detail::parallel_rows(res, [&](std::uint32_t z) {
        if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return;
        for (std::uint32_t x = 0; x < res; ++x) {
            const glm::vec2 m(origin_m.x + static_cast<float>(x) * spacing + half_tile,
                              origin_m.y + static_cast<float>(z) * spacing + half_tile);
            map.heights[static_cast<std::size_t>(z) * res + x] =
                compose_height(noise, m * per_m, params) * params.height_m;
        }
    });
    if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return {};
    const auto [lo, hi] = std::ranges::minmax(map.heights);
    map.min_height = lo;
    map.max_height = hi;
    return map;
}

std::future<Heightmap> generate_async(TerrainParams params, CancelToken cancel) {
    return std::async(std::launch::async, [params, cancel = std::move(cancel)] {
        QUAT_THREAD_NAME("terrain generator");
        QUAT_ZONE_N("generate_terrain_tile");
        return generate(params, cancel.get());
    });
}

} // namespace engine::terrain
