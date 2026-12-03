#pragma once

// Parameters of the `vista` terrain synthesis (ROADMAP R27.1; design in
// docs/terrain-synthesis.md): a whole-world stream-power pass refined per
// tile by derivative-aware ridged noise, a gully filter and grid erosion in
// shared corner blocks. TerrainParams::vista holds them; the classic synthesis ignores
// them.

#include <cstdint>

namespace engine::terrain {

enum class Synthesis : std::uint8_t {
    classic, // FBM + domain warp + per-tile erosion (R10.2 / R14)
    vista,   // world pass + refinement + corner-block erosion (R27.1)
};

// Limits where parameters enter the engine (the codec, terrain.set).
inline constexpr std::uint32_t min_world_resolution = 65;
inline constexpr std::uint32_t max_world_resolution = 1025;
inline constexpr std::uint32_t max_stream_power_steps = 4000;
inline constexpr float         max_relief_m = 6000.0F;
inline constexpr float         min_world_size_m = 4000.0F;
inline constexpr float         max_world_size_m = 131072.0F;
// The world pass's cost is world_resolution² x stream_power_steps (one CPU
// solve per world, docs/terrain-synthesis.md): bounded to 1025² at 1000
// steps (513² at 3992).
inline constexpr std::uint64_t max_world_texel_steps = 1025ULL * 1025ULL * 1000ULL;

struct VistaParams {
    // The world pass (WorldMap): one per (world_seed, world_size,
    // world_resolution, relief, uplift, stream-power fields), shared by
    // every tile, centred on tile (0, 0).
    std::uint32_t world_seed = 7;
    float         world_size_m = 49152.0F;   // side of the world square, m
    std::uint32_t world_resolution = 513;    // texels per side (odd)
    float         relief_m = 2600.0F;        // highest peak above the base level
    float         uplift = 1.0F;             // uplift belt strength (0 flattens the ranges)
    std::uint32_t stream_power_steps = 1000; // stream-power erosion steps; 0 skips it
    float         stream_power_k = 1.0F;     // fluvial erodibility (relative)
    // Tile refinement.
    float ridge_sharpness = 0.6F; // 0 rounded crests .. 1 knife-edge arêtes
    float detail = 0.32F;         // ridged-detail amplitude, fraction of relief
    float gullies = 0.5F;         // gully filter strength (0 disables)
    // Tile erosion: TerrainParams::grid (iterations, rates, talus), run over
    // blocks centred on tile corners (terrain::vista_block_layout) that the
    // 4 tiles around each corner blend.

    friend bool operator==(const VistaParams&, const VistaParams&) = default;
};

// The largest stream_power_steps within max_world_texel_steps at
// `world_resolution` (capped at max_stream_power_steps).
[[nodiscard]] constexpr std::uint32_t max_stream_power_steps_at(std::uint32_t world_resolution) {
    const std::uint64_t texels =
        static_cast<std::uint64_t>(world_resolution < 1 ? 1 : world_resolution) * world_resolution;
    const std::uint64_t fit = max_world_texel_steps / texels;
    return fit < max_stream_power_steps ? static_cast<std::uint32_t>(fit) : max_stream_power_steps;
}
[[nodiscard]] constexpr bool world_pass_within_limits(const VistaParams& v) {
    return v.world_resolution <= max_world_resolution &&
           v.stream_power_steps <= max_stream_power_steps_at(v.world_resolution);
}

} // namespace engine::terrain
