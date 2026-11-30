#pragma once

// WorldMap — the whole-world, low-resolution pass of the vista synthesis
// (ROADMAP R27.1; docs/terrain-synthesis.md).
//
// A square of VistaParams::world_size_m metres at world_resolution texels,
// centred on the centre of tile (0, 0). Built once per world and shared by
// every tile, so the large features it holds (ranges, main valleys, ridge
// lines) continue across tile borders.
//
//   1. Noise: a continental shape (initial heights) and an uplift mask whose
//      ridged, domain-warped belts become the mountain ranges.
//   2. Stream-power erosion with uplift (Cordonnier, Braun, Cani, Benes,
//      Galin, Peytavie & Guérin 2016, "Large Scale Terrain Generation from
//      Tectonic Uplift and Fluvial Erosion"):
//          dh/dt = U - K A^m S^n + D lap(h),   m = 1/2, n = 1
//      with the implicit receiver update of Braun & Willett 2013 ("A very
//      efficient O(n), implicit and parallel method to solve the stream
//      power equation"), written as Jacobi sweeps the way Schott, Paris,
//      Guérin, Galin & Peytavie 2023 ("Large-scale terrain authoring through
//      interactive erosion simulation") run it on the GPU: each step
//      computes multiple-flow-direction routing weights (Freeman 1991),
//      drainage-accumulation sweeps (A converges along the network over
//      successive steps), then the height update against the receivers'
//      previous heights. Depressions fill to their spill height (lakes
//      become alluvial flats); the world border and low continent are the
//      base level. Every sweep reads only the previous state, so the result
//      is independent of the thread count.
//   3. Normalisation to relief_m, then the masks tiles read: uplift,
//      normalised log drainage, ridge.
//
// Units inside the simulation are texels (cell = 1, a texel's own drainage
// area = 1); heights are rescaled to metres afterwards, so the stream-power
// constants do not depend on world_size_m.
//
// Determinism: this CPU solve is the only one. GPU tiles (TerrainVistaSynth)
// and CPU tiles take the same map from world_map_for, so tiles of one world
// share it bit for bit on any device. It uses only correctly rounded IEEE
// operations (+ - * / sqrt, min / max, frexp; its log2 is a series on top
// of those) and an integer hash, and
// engine_terrain builds with floating-point contraction off, so the same
// build of the same seed gives the same bits on every platform
// (docs/terrain-synthesis.md, "Determinism").

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "engine/terrain/vista_params.hpp"

namespace engine::terrain {

struct WorldMap {
    std::uint32_t      resolution = 0; // texels per side
    float              size_m = 0.0F;  // side, metres
    std::vector<float> height;         // metres above the base level
    std::vector<float> uplift;         // [0, 1] mountain-belt mask
    std::vector<float> drainage;       // [0, 1] log2(drainage area) / log2(max area)
    std::vector<float> ridge;          // [0, 1] ridge-line mask (high, little drainage)
    float              max_height = 0.0F;

    [[nodiscard]] bool valid() const {
        const std::size_t n = static_cast<std::size_t>(resolution) * resolution;
        return resolution >= 3 && height.size() == n && uplift.size() == n &&
               drainage.size() == n && ridge.size() == n;
    }
    [[nodiscard]] float cell_m() const { return size_m / static_cast<float>(resolution - 1); }
};

// The world's fields at one point (vista_synth.cpp samples them for a tile
// texel): height (m) and its gradient (m / m) through a cubic B-spline,
// drainage the same way, uplift and ridge bilinearly.
struct WorldSample {
    float     height = 0.0F;
    glm::vec2 grad{0.0F};
    float     uplift = 0.0F;
    float     drainage = 0.0F;
    float     ridge = 0.0F;
};

// --- Stream-power simulation ------------------------------------------------

// Per-step constants.
struct StreamPowerStep {
    float erode_dt = 0.0F;  // dt x K
    float diffusion = 0.0F; // dt x D (<= 0.2: the explicit Laplacian is stable)
    float uplift_dt = 0.0F; // dt x U_max (the mask scales it)
    float fill = 0.0F;      // a filled depression's rise above its spill point
};
// Drainage-accumulation sweeps per stream-power step.
inline constexpr std::uint32_t stream_power_drainage_sweeps = 2;
[[nodiscard]] StreamPowerStep stream_power_step(const VistaParams& params);

// The simulation state, texel units: heights, the uplift mask, drainage
// area, the reciprocal of each texel's total multiple-flow-direction weight
// (0: a pit, flat or outlet) and the routing weights themselves.
struct StreamPowerState {
    std::uint32_t      resolution = 0;
    std::vector<float> height;
    std::vector<float> uplift;  // [0, 1] mask (rate uplift_dt x mask); < 0: base level
    std::vector<float> area;
    std::vector<float> inv_flow;
    std::vector<float> weights;     // 8 per texel: normalised MFD outflow weights (this step)
    std::vector<float> slope_scale; // 8 per texel: 1 / distance x the fixed routing jitter
    std::vector<float> scratch;     // ping-pong half of area / height
};

// Neighbour order of the routing directions: (dx, dz); k and 7 - k are
// opposite.
inline constexpr std::array<glm::ivec2, 8> stream_power_offsets{
    {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}}};

// Step 1 of the world pass: initial heights and the uplift mask (noise).
[[nodiscard]] StreamPowerState world_initial_state(const VistaParams& params);

// One stream-power step in place (routing, drainage sweeps, heights).
void stream_power_iterate(StreamPowerState& state, const StreamPowerStep& step);

// Step 3: the map from a simulated state (normalised to relief_m).
[[nodiscard]] WorldMap finish_world_map(const VistaParams& params, const StreamPowerState& state);

// The whole pass on the CPU (the reference). Returns an invalid map once
// `cancel` is set.
[[nodiscard]] WorldMap build_world_map(const VistaParams& params,
                                       const std::atomic<bool>* cancel = nullptr);

// True when `a` and `b` build the same world.
[[nodiscard]] bool same_world(const VistaParams& a, const VistaParams& b);

// The world `params` describe, from a process-wide cache (the last few
// worlds): built on the calling thread on a miss; concurrent callers for the
// same world, CPU tiles and the GPU backend alike, wait for that one build.
// Null when `cancel` stopped the build.
[[nodiscard]] std::shared_ptr<const WorldMap> world_map_for(const VistaParams& params,
                                                            const std::atomic<bool>* cancel = nullptr);
// Without building: the cached map, or null.
[[nodiscard]] std::shared_ptr<const WorldMap> cached_world_map(const VistaParams& params);
// Empties the cache (tests).
void clear_world_map_cache();

} // namespace engine::terrain
