#pragma once

// CDLOD terrain LOD settings (ROADMAP R27.2), on the Terrain component.
// The algorithm itself is engine/terrain/cdlod.hpp.

#include <cstdint>

namespace engine::terrain {

struct CdlodConfig {
    float         tile_size_m = 2000.0F;
    std::uint32_t tile_resolution = 1025;
    // LOD-0 range in leaf-node sizes; quality vs triangle count. Values below
    // cdlod_min_distance_ratio would let neighbours differ by two levels.
    float lod_distance_ratio = 5.0F;
    // Where in each level's range the morph to the next level starts.
    float morph_start = 0.7F;
    // Horizon: nothing beyond this distance is drawn (with a far field).
    float view_distance_m = 40'000.0F;
    // With a far field the quadtree covers the horizon; without one it is
    // bounded by the loaded tiles (one root per tile).
    bool far_field = true;
};

} // namespace engine::terrain
