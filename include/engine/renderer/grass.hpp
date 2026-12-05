#pragma once

// GPU grass (ROADMAP R9.3): settings, the camera-centred candidate grid and
// the CPU reference of the per-cell placement and distance LOD that
// grass_generate.slang implements (tests compare the two; see grass_pass.hpp
// for the passes).
//
// Placement: world XZ is divided into square cells of `grass_cell_size()`
// (one candidate blade per cell, i.e. a jittered grid at `density`). Every
// random property of a blade derives from a hash of its world cell index and
// the seed, so blades are fixed in the world: moving the camera only changes
// which cells are evaluated, never where a blade stands (no swimming).
//
// Distance LOD: within `lod_start * radius` every candidate is kept; beyond,
// the kept fraction falls smoothly to `far_density` at the radius, and the
// last `grass_edge_band` of the radius fades to nothing. A blade is kept
// while its random threshold is below the kept fraction and shrinks to zero
// height over the last `grass_fade_band` of thresholds before it is dropped,
// so blades thin out without popping. A second, screen-space term thins
// blades whose projected width falls below `min_blade_px` (the pixel
// footprint: sub-pixel blades only alias). Survivors widen by the inverse of
// the kept fraction (up to `grass_max_width_scale`), so the field's projected
// coverage (blades x width) holds at lower blade counts (area-preserving
// thinning: Cook et al., "Stochastic Simplification of Aggregate Detail",
// SIGGRAPH 2007). Blades closer than
// `lod_start * radius` draw with `grass_near_segments`, the rest with
// `grass_far_segments`.
//
// Clumping (grass v2, after Ghost of Tsushima's procedural grass: Eric
// Wohllaib, "Procedural Grass in 'Ghost of Tsushima'", GDC 2021): blades
// belong to the nearest of a jittered grid of clump centres (a Voronoi
// partition, `clump_size` apart) and are pulled toward it by
// `clump_strength`. A clump shares a height scale, a facing / lean direction
// and a dryness, so the field reads as tufts rather than an even carpet of
// spikes; every blade still varies on its own hash. Like the blades, clump
// centres hash their world cell, so clumps never move with the camera.

#include <array>
#include <cstdint>
#include <span>

#include <glm/glm.hpp>

namespace engine::renderer {

// Every field is in metres / seconds / degrees; colours are linear RGB.
struct GrassSettings {
    std::uint32_t seed = 1;
    float         density = 40.0F; // candidate blades per m^2
    float         radius = 40.0F;  // grass exists within this distance of the camera
    glm::vec2     height_range{0.35F, 0.75F};
    glm::vec2     width_range{0.035F, 0.06F};
    glm::vec3     base_color{0.045F, 0.085F, 0.018F};
    glm::vec3     tip_color{0.30F, 0.36F, 0.10F};
    glm::vec2     wind_direction{1.0F, 0.0F}; // XZ, normalised by sanitize
    float         wind_strength = 0.35F;      // 0 = still; 1 = tips bend ~45 degrees
    float         wind_frequency = 0.5F;      // gust waves per second
    glm::vec2     slope_deg{0.0F, 40.0F};     // grow where the ground slope is in range
    glm::vec2     height_m{-10000.0F, 10000.0F}; // ...and the ground height is in range
    bool          terrain_only = true;        // false: flat ground at ground_y off-terrain
    float         ground_y = 0.0F;
    float         lod_start = 0.3F;   // fraction of radius where thinning begins
    float         far_density = 0.2F; // fraction of candidates kept at the radius
    // Grass v2 (clumping, colour variation, ground blending, pixel LOD).
    float         clump_size = 0.5F;      // metres between clump centres; 0 = no clumps
    float         clump_strength = 0.35F; // fraction of the way each root moves to its clump centre
    float         color_variation = 0.35F; // per-blade hue / value spread (0 = uniform)
    glm::vec3     dry_color{0.33F, 0.25F, 0.09F}; // tip colour of dry clumps (linear)
    float         dry_fraction = 0.15F;   // share of clumps that are dry
    float         root_tint = 0.6F;       // blade roots blend into the ground's albedo
    // Diffuse transmission of the blades (KHR_materials_diffuse_transmission
    // in the GBuffer): the share of the diffuse light that passes through a
    // blade, so grass lit from behind glows instead of greying out.
    float         translucency = 0.45F;
    // Whether decals (R24.3) paint the blades standing in their box. The
    // ground under the blades takes them either way; off, a decal never
    // tints a blade (a painted blade would look like paint on the grass).
    bool          receive_decals = true;
    // The ground under and beyond the blades is tinted toward a thatch colour
    // near the camera and toward the blades' average colour at the radius and
    // beyond, so gaps read as undergrowth and the field does not end at the radius.
    glm::vec3     ground_cover_color{0.050F, 0.050F, 0.016F};
    float         ground_cover = 0.35F;     // tint strength near the camera
    float         far_ground_cover = 0.6F;  // tint strength at and beyond the radius
    float         min_blade_px = 1.0F;      // projected width below which blades thin out
    // Seasons (R25.2, SeasonalGrass): how far the field has dried at the
    // middle of spring, summer, autumn and winter (0 = as authored, 1 = every
    // clump dry), blended by the scene's season weights; and how much fresher
    // spring growth is (a lighter, yellower green). Without a season in the
    // scene neither applies.
    std::array<float, 4> season_dryness{0.0F, 0.0F, 0.7F, 0.85F};
    float                spring_freshness = 0.3F;
};

// The season's look of a field: its dryness (0..1) and spring freshness at
// the scene's season weights (spring, summer, autumn, winter).
struct GrassSeasonLook {
    float dryness = 0.0F;
    float freshness = 0.0F;
};
[[nodiscard]] GrassSeasonLook grass_season_look(const GrassSettings& settings,
                                                const std::array<float, 4>& weights);

// The settings the field draws with in that season: the dry share of clumps
// raised toward 1 by the dryness (grass v2 dries whole clumps toward
// dry_color, blade by blade), and the green ramp lightened by the freshness.
// The ground cover's mean colour follows from them.
inline constexpr glm::vec3 grass_spring_tint{0.55F, 0.9F, 0.25F}; // per unit freshness
[[nodiscard]] GrassSettings grass_seasonal_settings(const GrassSettings& settings,
                                                    const std::array<float, 4>& weights);

inline constexpr std::uint32_t grass_tile_cells = 8; // compute workgroup: 8x8 cells
inline constexpr std::uint32_t grass_near_segments = 7;
inline constexpr std::uint32_t grass_far_segments = 3;
inline constexpr float         grass_edge_band = 0.1F;  // fraction of radius
inline constexpr float         grass_fade_band = 0.15F; // fraction of thresholds
// Below the layer's steepest slope, density thins to zero over this many
// degrees instead of stopping at a hard edge (isolated steep texels then
// thin the field rather than punch bare holes into it).
inline constexpr float         grass_slope_fade_deg = 8.0F;
inline constexpr float         grass_max_width_scale = 4.0F;
// Floor of the pixel-footprint thinning (grass_footprint_keep).
inline constexpr float         grass_min_footprint_keep = 0.05F;
// Mixed into the seed for clump centres (grass_common.slang CLUMP_SALT).
inline constexpr std::uint32_t grass_clump_salt = 0x5BD1E995U;
// Candidate cells evaluated per frame; denser or larger fields coarsen the grid.
inline constexpr std::uint64_t grass_max_cells = 1ULL << 24;
// Blades one frame can draw (per frame slot; 16 bytes each).
inline constexpr std::uint32_t grass_max_blades = 1U << 21;
inline constexpr std::uint32_t grass_max_height_tiles = 4;

// Clamps every field into its valid range (codec ranges) and normalises the
// wind direction.
[[nodiscard]] GrassSettings sanitize(const GrassSettings& settings);

// Indices of one blade strip (2 * segments + 1 vertices: a pair per level,
// one tip vertex), as a triangle list: (segments - 1) quads + the tip.
[[nodiscard]] constexpr std::uint32_t grass_index_count(std::uint32_t segments) {
    return (segments - 1) * 6 + 3;
}

// The grid of candidate cells around the camera, aligned to world cells.
struct GrassGrid {
    float      cell_size = 0.0F; // metres
    glm::ivec2 origin{0};        // world cell (x, z) of grid cell (0, 0)
    glm::uvec2 cells{0};         // cells per side (x, z), whole tiles
    glm::uvec2 groups{0};        // compute groups (x, z)
};

// 1 / sqrt(density), grown when the disc would exceed grass_max_cells.
[[nodiscard]] float grass_cell_size(const GrassSettings& settings);
[[nodiscard]] GrassGrid grass_grid(const GrassSettings& settings, const glm::vec3& camera);

// Fraction of candidates kept at `distance` from the camera (1 near, falling
// to far_density, then 0 across the outer edge band), and its thinning part
// alone (without the edge fade), which sets the width compensation.
[[nodiscard]] float grass_keep_fraction(const GrassSettings& settings, float distance);
[[nodiscard]] float grass_thinning(const GrassSettings& settings, float distance);

// Pixel-footprint thinning: the fraction kept so that a blade of the
// settings' mean width, widened by 1 / fraction, spans `min_blade_px` pixels
// at `distance`. `pixels_per_metre_at_1m` is the projection's vertical scale
// (viewport height / (2 tan(fov_y / 2))); 0 disables the term (returns 1).
// Never below far_density's floor of 0.05, so a distant field keeps blades.
[[nodiscard]] float grass_footprint_keep(const GrassSettings& settings, float distance,
                                         float pixels_per_metre_at_1m);
// Width multiplier of a blade whose cell is thinned to `thinning` (thinning
// times the footprint term): 1 / thinning, capped at grass_max_width_scale.
[[nodiscard]] float grass_width_scale(float thinning);

// Ground normal.y at which the slope fade begins (full density at or above
// it, thinning to 0 at the steepest allowed slope's normal.y); -2 when the
// layer allows every slope (no fade). Sent to the GPU as GrassParams.ground.z.
[[nodiscard]] float grass_slope_fade_start(const GrassSettings& settings);
// Fraction of candidates kept on ground whose normal has this y, from the
// slope fade alone (1 on gentle ground, 0 at the steepest allowed slope).
// Multiplies grass_keep_fraction; the hard slope limits still apply.
[[nodiscard]] float grass_slope_keep(const GrassSettings& settings, float normal_y);

// Ground keep of a blade on ground whose normal has this y and whose terrain
// edit grass mask (G19.1, the RGBA8 paint's alpha) is `mask` in [0, 1]: the
// slope fade times the mask. A painted-out path thins the field exactly as a
// steep slope does (blades shrink, then drop, no hard edge), and ground a
// flatten stamp levelled regains the density its old slope faded away. The
// ground cover (grass_ground.slang) uses the same factor, so a path is not
// tinted grass-green either.
[[nodiscard]] float grass_ground_keep(const GrassSettings& settings, float normal_y, float mask);

// Distance from `centre` (world XZ) to the nearest point outside the union of
// the square tiles `rects` (x, z: minimum corner; z component of the vec3:
// side length), capped at `max_distance`; 0 when `centre` itself is outside.
// The ground cover fades out before it: beyond the bound tiles it has no
// ground height to match (the flat-ground fallback is wrong over terrain).
// Sampled along 128 directions in steps of max_distance / 256 (deterministic).
[[nodiscard]] float grass_tile_coverage(std::span<const glm::vec3> rects, glm::vec2 centre,
                                        float max_distance);
// The ground cover's outer fade (start, end) in metres from the camera (XZ):
// unbounded (both infinite) on flat ground without tiles; otherwise ending at
// min(tile coverage, 1.5 x radius) and starting at the radius (or two thirds
// of the end, when the tiles cover less than the radius).
[[nodiscard]] glm::vec2 grass_cover_fade(const GrassSettings& settings, float tile_coverage,
                                         bool has_tiles);

// Blade buffer regions: near-LOD blades at [0, near), far-LOD at [near, near + far).
struct GrassCapacity {
    std::uint32_t near = 0;
    std::uint32_t far = 0;
};
[[nodiscard]] GrassCapacity grass_capacity(const GrassSettings& settings);

// pcg3d (Jarzynski & Olano 2020), bit-identical to grass_common.slang.
[[nodiscard]] glm::uvec3 grass_pcg3d(glm::uvec3 v);

// The clump a point belongs to: the nearest jittered clump centre among the
// 3x3 clump cells around it, and the clump's hash (its shared traits).
struct GrassClump {
    glm::vec2     centre{0.0F};
    std::uint32_t hash = 0;
};
[[nodiscard]] GrassClump grass_clump(const GrassSettings& settings, glm::vec2 xz);
// Farthest a root can move toward its clump centre (metres): the clump-cell
// diagonal times the pull. Culling bounds grow by it.
[[nodiscard]] float grass_max_clump_pull(const GrassSettings& settings);
// Tallest blade the settings can grow: clumps scale their blades' heights by
// up to grass_clump_max_height_scale.
inline constexpr float grass_clump_max_height_scale = 1.2F;
[[nodiscard]] float grass_max_blade_height(const GrassSettings& settings);

// The candidate of world cell (x, z): jittered root position (pulled toward
// its clump centre), keep threshold in [0, 1), the 16-bit variation hash the
// vertex shader derives the blade's shape from, and the clump's hash.
struct GrassCandidate {
    glm::vec2     root_xz{0.0F};
    float         threshold = 0.0F;
    std::uint32_t hash = 0;
    std::uint32_t clump_hash = 0;
};
[[nodiscard]] GrassCandidate grass_candidate(const GrassSettings& settings, float cell_size,
                                             glm::ivec2 cell);

// Height multiplier of a kept blade (0 when dropped): 1 while the threshold
// is well below the kept fraction, falling to 0 as it reaches it.
[[nodiscard]] float grass_blade_fade(float keep, float threshold);

// Gribb-Hartmann planes of a view-projection (Vulkan depth [0, 1]),
// normalised and pointing inward: left, right, bottom, top, near, far.
[[nodiscard]] std::array<glm::vec4, 6> grass_frustum_planes(const glm::mat4& view_proj);

} // namespace engine::renderer
