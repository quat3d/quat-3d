#pragma once

// Vista tile refinement (ROADMAP R26.1; docs/terrain-synthesis.md): the
// pre-erosion height of a vista tile texel — the world map's height plus
// derivative-damped ridged detail plus the gully filter — as a pure function
// of the world texel lattice index, so neighbouring tiles agree exactly on
// their shared edge. The evaluation itself is private to the generator
// (src/terrain/vista_eval.hpp); assets/shaders/lib/terrain_vista.slang
// mirrors it op for op.

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "engine/terrain/generator.hpp"
#include "engine/terrain/world_map.hpp"

namespace engine::terrain {

// Gully-filter octaves and the first one's wavelength in texels of the tile.
inline constexpr std::uint32_t vista_gully_octaves = 3;
inline constexpr float         vista_gully_wavelength_texels = 40.0F;

// Constants of one tile's refinement, computed once on the CPU (no division
// on the GPU) and fed to both sides.
struct VistaShape {
    float noise_scale = 0.0F;     // noise units per lattice step (noise_texel_scale)
    float noise_per_m = 0.0F;     // noise units per metre
    float cell_m = 0.0F;          // metres per lattice step
    float origin_m = 0.0F;        // local metres of lattice index 0 (-tile_size / 2)
    float warp = 0.0F;            // warp_strength x base_frequency (noise units)
    float relief_m = 0.0F;
    float inv_relief = 0.0F;
    float detail_m = 0.0F;        // detail x relief
    float sharpness = 1.0F;       // ridge exponent: 1 + 3 x ridge_sharpness
    float damping = 0.0F;         // IQ slope damping constant (per (m/m)^2)
    float gullies = 0.0F;         // gully amplitude factor
    std::array<float, vista_gully_octaves> gully_wavelength_m{};
    std::array<float, vista_gully_octaves> gully_inv_wavelength{};
    // World map sampling: texel coordinate = local_m x world_inv_cell + world_centre.
    float world_inv_cell = 0.0F;
    float world_centre = 0.0F;
    int   octaves = 7;
    float lacunarity = 2.0F;
    float gain = 0.5F;
};
[[nodiscard]] VistaShape vista_shape(const TerrainParams& params, const WorldMap& world);

// Halo of a vista tile's erosion domain, texels on each side.
[[nodiscard]] std::uint32_t vista_halo(std::uint32_t resolution);

// Tile-local erosion weight of a vista tile at texel (x, z) (may lie in the
// halo, outside [0, resolution)): 0 on the outer border band of the tile
// (and beyond), ramping to 1 inside. Narrower than grid_erosion_fade: the
// halo already makes neighbours' erosion agree near the border.
[[nodiscard]] float vista_seam_fade(std::int32_t x, std::int32_t z, std::uint32_t resolution);

} // namespace engine::terrain
