#pragma once

// The ocean surface mesh (ROADMAP R16.1): which patches to draw, and the
// vertex function lib/ocean_surface.slang evaluates.
//
// The sea is an infinite plane, drawn as a camera-centred set of nested
// regular grids anchored in world space: a CDLOD quadtree (F. Strugar,
// "Continuous Distance-Dependent Level of Detail for Rendering Heightmaps",
// JGT 14(4), 2009) over the plane, whose level-l nodes are 2 x 2 patches of
// k_ocean_patch_quads quads of size cell0 * 2^l. Vertices sit on fixed world
// grid points, so the surface never swims as the camera moves or turns (the
// failure of projected grids), the displacement textures are sampled at the
// same world positions every frame (TAA sees a stable surface), and motion
// vectors are exact. Strugar's distance morph moves odd grid vertices onto
// the next level's grid toward the end of each level's range, so
// neighbouring patches meet without cracks or T-junctions and LOD changes
// never pop. Selection is a few hundred nodes on the CPU per frame.

#include <array>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace engine::renderer {

inline constexpr std::uint32_t k_ocean_patch_quads = 16; // per patch side
inline constexpr std::uint32_t k_ocean_max_levels = 16;

struct OceanLodConfig {
    float cell0_m = 0.25F;           // finest grid spacing
    float lod_ratio = 4.0F;          // level-0 range in level-0 node sizes
    float morph_start = 0.7F;        // fraction of each range where the morph begins
    float view_distance_m = 30000.0F; // the farthest water drawn
};

struct OceanLodLevels {
    std::uint32_t count = 0;
    float cell0_m = 0.0F;
    float range0_m = 0.0F;    // level l's range is range0 * 2^l
    float morph_start = 0.0F; // as OceanLodConfig
    [[nodiscard]] float cell(std::uint32_t l) const { return cell0_m * static_cast<float>(1U << l); }
    [[nodiscard]] float node(std::uint32_t l) const {
        return cell(l) * static_cast<float>(2 * k_ocean_patch_quads);
    }
    [[nodiscard]] float range(std::uint32_t l) const { return range0_m * static_cast<float>(1U << l); }
};

[[nodiscard]] OceanLodLevels ocean_lod_levels(const OceanLodConfig& config);

// The smallest lod_ratio for which neighbouring patches differ by at most
// one level with `morph_start` (Strugar's condition: a level's morph region
// starts beyond the farthest point of the finer level's nodes).
[[nodiscard]] float ocean_min_lod_ratio(float morph_start);

// One patch to draw: its corner relative to the eye (x, z), the grid
// spacing and the level.
struct OceanPatch {
    glm::vec2     corner_rel{0.0F};
    float         cell = 0.0F;
    std::uint32_t level = 0;
};

struct OceanLodView {
    glm::dvec3 eye{0.0};           // world position
    float      sea_level = 0.0F;   // world y of the calm surface
    float      wave_extent_m = 0.0F; // max |displacement| (vertical and horizontal)
    std::array<glm::vec4, 6> frustum{}; // planes in eye-relative space (xyz normal, w); none culled when all zero
};

// Strugar's LODSelect over the world-aligned roots around the eye. Patches
// come sorted by (level, z, x) so results compare equal across runs.
[[nodiscard]] std::vector<OceanPatch> ocean_select(const OceanLodLevels& levels,
                                                   const OceanLodView& view);

// One morphed vertex (the CPU reference of the vertex shader): grid
// coordinate (gx, gz) in [0, k_ocean_patch_quads] of `patch`, returns the
// eye-relative (x, z) of the morphed grid point and the morph factor.
struct OceanVertex {
    glm::vec2 xz_rel{0.0F};
    float     morph = 0.0F;
};
[[nodiscard]] OceanVertex ocean_vertex(const OceanLodLevels& levels, const OceanLodView& view,
                                       const OceanPatch& patch, std::uint32_t gx, std::uint32_t gz);

} // namespace engine::renderer
