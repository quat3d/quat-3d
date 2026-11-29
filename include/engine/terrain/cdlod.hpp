#pragma once

// CDLOD quadtree selection and vertex morphing — CPU reference (ROADMAP R27.2).
//
// F. Strugar, "Continuous Distance-Dependent Level of Detail for Rendering
// Heightmaps", Journal of Graphics, GPU, and Game Tools 14(4), 2009.
//
// The quadtree is implicit and world-aligned on the CDLOD lattice
// (height_pages.hpp): a level-l node is cdlod_node_quads * 2^l lattice
// units on a side, its corner a multiple of that; tiles are the nodes of
// level `tile_level`. Strugar's LODSelect, per node N of level l:
//   - N's box (lattice rect x the composite height bounds) outside the
//     sphere of range[l] around the eye: N is not handled here (its parent
//     draws that quadrant at the parent's level);
//   - l == 0, or N's box outside range[l - 1]: draw N whole;
//   - otherwise visit the children and draw, at level l, each quadrant whose
//     child was not handled.
// Everything is drawn as 16x16-quad patches (a whole node is its four
// quadrants), so one instanced mesh serves every node and quadrant.
//
// Morph (Strugar §2.3): a vertex at distance d from the eye moves its odd
// grid coordinates toward the even neighbour by k = clamp((d - morph_start)
// / (range - morph_start), 0, 1); at k = 1 a level-l patch edge lies on the
// level-(l + 1) grid. Ranges double per level and morph regions start late
// enough (cdlod_levels checks it against the node diagonal) that
// neighbouring patches differ by at most one level and meet with k = 1 on
// the finer side and k = 0 on the coarser one: no cracks, no T-junctions.
//
// renderer::TerrainCdlod runs the same selection in terrain_lod_select.slang
// and the same vertex function in lib/terrain_cdlod.slang.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/terrain/cdlod_config.hpp"
#include "engine/terrain/height_pages.hpp"

namespace engine::terrain {

inline constexpr std::uint32_t cdlod_node_quads = 32;
inline constexpr std::uint32_t cdlod_patch_quads = 16;
inline constexpr std::uint32_t cdlod_max_levels = 16;


// Smallest lod_distance_ratio for a morph_start: a node's 3D diagonal (with
// up to 45° of mean relief) must fit inside the morph-free part of the next
// level's range (see cdlod_levels).
[[nodiscard]] float cdlod_min_distance_ratio(float morph_start);

struct CdlodLevels {
    float         quad_m = 1.0F;       // metres per lattice unit (leaf quad)
    std::int32_t  quads_per_tile = 1024;
    float         tile_texel_step = 1.0F; // lattice units per tile texel
    std::uint32_t tile_level = 5;      // level whose nodes are tiles
    std::uint32_t top_level = 5;       // root level
    float         view_distance_m = 40'000.0F;
    bool          far_field = true;
    std::array<float, cdlod_max_levels> range{};       // metres
    std::array<float, cdlod_max_levels> morph_start{}; // metres

    [[nodiscard]] std::int32_t node_quads(std::uint32_t level) const {
        return static_cast<std::int32_t>(cdlod_node_quads) << level;
    }
};

// Levels for a configuration (out-of-range fields are clamped).
[[nodiscard]] CdlodLevels cdlod_levels(const CdlodConfig& config);

struct CdlodNode {
    glm::ivec2    corner{0, 0}; // lattice index of the minimum corner
    std::uint32_t level = 0;
};

struct CdlodPatch {
    glm::ivec2    corner{0, 0}; // lattice index of the minimum corner
    std::uint32_t level = 0;    // grid spacing 2^level, morphs toward level + 1
    bool          near = false; // inside one loaded tile (that tile's material)

    friend bool operator==(const CdlodPatch&, const CdlodPatch&) = default;
};

// The eye for selection and morphing.
struct CdlodView {
    glm::vec2 eye_lattice{0.0F}; // lattice position (x, z)
    float     eye_height = 0.0F; // metres, terrain-local (anchor y excluded)
    // Frustum planes in eye-relative metres (x, y, z = position - eye; inward,
    // w the distance term). All-zero planes cull nothing.
    std::array<glm::vec4, 6> planes{};
    // Planet radius for the far field's curvature (cdlod_curvature_drop);
    // 0 draws a flat world.
    float planet_radius_m = 0.0F;
};

// The ground radius of the atmosphere model (lib/atmosphere.slang
// ATMOS_GROUND_RADIUS, Hillaire 2020): the far field curves with the same
// planet the sky is computed for.
inline constexpr float cdlod_planet_radius_m = 6'360'000.0F;
// Curvature fades in between these horizontal distances from the eye, so the
// near tiles (and the flat physics height fields under them) stay flat.
inline constexpr float cdlod_curvature_start_m = 1'000.0F;
inline constexpr float cdlod_curvature_full_m = 4'000.0F;

// How far a point `d` metres (horizontally) from the eye sits below the eye's
// tangent plane on a sphere of `radius`: R - sqrt(R² - d²), written as
// d² / (R + sqrt(R² - d²)) so it stays exact for d << R (no cancellation),
// times the near fade above. ~d² / 2R: 7.9 m at 10 km, 126 m at 40 km. The
// same function lowers every vertex (CDLOD morph distance included), so
// patches still meet exactly. Planetary terrain rendering on a sphere
// tangent to the viewer as in Outerra (B. Kemen, "Outerra" blog, 2009-2012)
// and Bruneton & Neyret 2008's ground model.
[[nodiscard]] float cdlod_curvature_drop(float d, float radius);

// Geometric horizon on a sphere of `radius`: the tangent distance from an eye
// `eye_height` above the lowest terrain (`min_height`), plus the tangent
// distance from the highest terrain (`max_height`) — the farthest a peak can
// still rise above the horizon: sqrt(2Ra + a²) + sqrt(2Rb + b²) with
// a = eye - min, b = max - min. Heights in terrain-local metres; radius 0
// (flat): infinite.
[[nodiscard]] float cdlod_horizon_distance(float eye_height, float min_height, float max_height,
                                           float radius);

// Gribb-Hartmann planes (Vulkan depth [0, 1]) of an eye-relative view-projection.
[[nodiscard]] std::array<glm::vec4, 6> cdlod_frustum_planes(const glm::mat4& view_proj_rel);

// Roots: with a far field, the top-level nodes within the view distance;
// without one, the loaded tiles (`tiles`) at the tile level.
[[nodiscard]] std::vector<CdlodNode> cdlod_roots(const CdlodLevels& levels, const CdlodView& view,
                                                 std::span<const glm::ivec2> tiles);

// Strugar's LODSelect over `roots`, breadth-first. Patches are sorted (level,
// z, x) so two runs (and the GPU result, sorted) compare equal.
[[nodiscard]] std::vector<CdlodPatch> cdlod_select(const CdlodLevels& levels,
                                                   const CdlodView& view,
                                                   std::span<const CdlodNode> roots,
                                                   const HeightComposite& heights);

// One morphed patch vertex: grid coordinate (gx, gz) in [0, cdlod_patch_quads].
struct CdlodVertex {
    glm::vec2 lattice{0.0F}; // morphed lattice position
    float     height = 0.0F; // H at the morphed position minus the curvature drop, metres
    float     morph = 0.0F;  // k
};
[[nodiscard]] CdlodVertex cdlod_vertex(const CdlodLevels& levels, const CdlodView& view,
                                       const HeightComposite& heights, const CdlodPatch& patch,
                                       std::uint32_t gx, std::uint32_t gz);

} // namespace engine::terrain
