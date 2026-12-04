#pragma once

// Vista tile refinement (ROADMAP R27.1; docs/terrain-synthesis.md): the
// pre-erosion height of a vista tile texel — the world map's height plus
// derivative-damped ridged detail plus the gully filter — as a pure function
// of the world texel lattice index; and the layout of the shared erosion
// blocks that keep eroded tiles continuous. The evaluation itself is private to the generator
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
    // Band limit: detail octaves and gully octaves shorter than this are
    // left out (0 on tiles; a far-field lattice sets about two of its texels).
    float min_wavelength_m = 0.0F;

    // Every member, so a field added later is part of the comparison without
    // anyone remembering to list it (the vista exactness guard keys on it).
    friend bool operator==(const VistaShape&, const VistaShape&) = default;
};
[[nodiscard]] VistaShape vista_shape(const TerrainParams& params, const WorldMap& world);

// --- Erosion blocks ----------------------------------------------------------
//
// Grid erosion is not local, so a tile eroded on its own disagrees with its
// neighbour at the shared edge. Vista tiles erode in shared blocks instead:
// square domains centred on the tile *corners* (a lattice staggered half a
// tile from the tiles), each block_resolution texels on a side. A tile texel
// is the blend of the 4 blocks around the tile's corners with separable
// smooth weights that sum to exactly 1 (a C1 partition of unity: s(a) and
// 1 - s(a), s the cubic smoothstep), changing over the middle `overlap` x 2
// texels of the tile and reaching 0 `margin` texels inside each block's
// border, where a finite domain's boundary effects live. Every block is a
// pure function of world coordinates and is shared by the 4 tiles around
// its centre, so:
//   * on a tile edge only the 2 blocks on that edge contribute (weight 1
//     across the edge): neighbouring tiles compute the same bits;
//   * nothing fades back to un-eroded ground: channels run across borders;
//   * a streamed window erodes each block once ((n + 1)^2 blocks for n^2
//     tiles; TerrainStreamer + the block cache).
struct VistaBlockLayout {
    std::uint32_t tile_resolution = 0;
    std::uint32_t overlap = 0;          // half-width of the blend zone, texels
    std::uint32_t margin = 0;           // block texels beyond the zone's far end
    std::uint32_t block_resolution = 0; // tile_resolution + 2 (overlap + margin)
    std::int32_t  half = 0;             // (block_resolution - 1) / 2: centre texel
};
[[nodiscard]] VistaBlockLayout vista_block_layout(std::uint32_t tile_resolution);

// Weight of the far block (the one centred on texel tile_resolution - 1) at
// tile texel x along one axis; the near block (centred on texel 0) weighs
// exactly 1 minus it. 0 at x = 0, 1 at x = tile_resolution - 1.
[[nodiscard]] float vista_block_weight(std::int32_t x, const VistaBlockLayout& layout);

// World texel lattice index of the centre of the block on corner (cx, cz)
// (each 0 or 1) of params.world_tile.
[[nodiscard]] glm::ivec2 vista_block_centre(const TerrainParams& params, glm::ivec2 corner);

} // namespace engine::terrain
