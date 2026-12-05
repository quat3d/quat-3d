#pragma once

// Biome — terrain-driven vegetation placement recipes (ROADMAP R14.4).
//
// A `biome` component on the terrain entity lists recipes. Each recipe places
// copies of one model wherever the terrain suits it: candidates on a
// world-space jittered cell lattice (one per cell, so tile edges cannot seam),
// each kept with a probability built from the recipe's rules over the ground
// (height, slope, aspect, a tree line) and the vista tiles' erosion fields
// (R27.1 flow / moisture, deposition, wear, curvature), times a clustering
// noise. Every candidate's randomness is an integer hash of (seed, recipe,
// cell), so its fate depends only on its own cell and the ground under it:
// streaming tiles in or out never moves another placement.
//
// Recipes compete by priority: a candidate is rejected when a candidate of a
// higher-priority recipe that passes its own rules stands within that
// recipe's clearance (its canopy radius), so trees keep their ground clear
// of the shrubs under them. The test reads only the competitor's own rules,
// not whether it was itself suppressed, so it reaches one clearance radius
// and no further, across tile edges included.
//
// The CPU reference is scene/biome_place.hpp; the GPU pass that places
// resident tiles (R14.4 PR 2) follows it and is tested against it. Soil depth
// is R27.6.

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace engine::scene {

// A range rule: full weight inside [min, max], falling smoothly to 0 over
// `soft` beyond either end (0: a hard edge). Disabled rules weigh 1.
struct BiomeRange {
    bool  enabled = false;
    float min = 0.0F;
    float max = 0.0F;
    float soft = 0.0F;
};

// Aspect: which way the slope faces. `facing_deg` is the downhill compass
// direction preferred (0 = +Z, 90 = +X); the weight is full where the
// alignment of the downhill direction with it (cosine, -1..1) is at least
// `min_alignment`, falling over `soft` below. Ignored on near-flat ground
// (slope under `flat_deg`), where aspect has no meaning.
struct BiomeAspect {
    bool  enabled = false;
    float facing_deg = 180.0F;
    float min_alignment = 0.0F;
    float soft = 0.25F;
    float flat_deg = 2.0F;
};

// Tree line: the weight falls from 1 to 0 over `falloff_m` below
// `altitude_m`, which rises by `aspect_shift_m` on slopes facing `warm_deg`
// (and drops by as much facing away), scaled by the slope's steepness
// (sin of its angle): sunny slopes carry trees higher.
struct BiomeTreeLine {
    bool  enabled = false;
    float altitude_m = 2000.0F;
    float falloff_m = 150.0F;
    float warm_deg = 180.0F;
    float aspect_shift_m = 0.0F;
};

// Clustering: the candidate's weight is scaled by 1 - strength + strength x
// noise, a smooth value noise of feature size `scale_m` (0 strength: none).
struct BiomeCluster {
    float scale_m = 25.0F;
    float strength = 0.0F;
};

struct BiomeRecipe {
    std::string name;
    std::string gltf_path; // the model, as instanced_mesh
    std::string gltf_node;
    float       density = 0.05F;     // placements per m² at full weight
    float       min_spacing = 0.0F;  // metres between any two of this recipe's placements
    bool        enabled = true;
    // Competition: higher priority wins. A placement keeps every candidate of
    // a lower-priority recipe at least `clearance_m` away (0: none), up to
    // k_biome_clearance_cells of its own cells.
    std::int32_t priority = 0;
    float        clearance_m = 0.0F;
    // Placed within this distance of the camera (in 128 m blocks; kept to
    // 64 m beyond, biome_blocks.hpp). The CPU reference ignores it.
    float range_m = 300.0F;
    // Rules over the ground.
    BiomeRange    height;           // metres
    BiomeRange    slope;            // degrees
    BiomeAspect   aspect;
    BiomeTreeLine tree_line;
    // Rules over the vista tiles' erosion fields (each 0..1; ignored on
    // classic tiles, which have none).
    BiomeRange flow;
    BiomeRange deposition;
    BiomeRange wear;
    BiomeRange curvature;
    BiomeCluster cluster;
    // How placements look.
    glm::vec2 scale_range{1.0F, 1.0F};
    bool      random_yaw = true;
    float     align_to_normal = 0.0F; // 0 upright .. 1 along the ground normal
    float     base_offset = 0.0F;     // metres along the placement's up
    // As instanced_mesh.
    float wind_scale = 1.0F;
    float lod_bias = 0.0F;
    float shadow_distance = 0.0F;
    bool  cast_shadows = true;
};

inline constexpr std::size_t k_max_biome_recipes = 32;
inline constexpr float       k_max_biome_density = 10.0F; // per m²
inline constexpr float       k_max_biome_range_m = 20000.0F;
// A clearance reaches at most this many of the recipe's own cells, so a
// competition test reads at most (2 x 3 + 1)² = 49 cells per competitor.
inline constexpr float       k_biome_clearance_cells = 3.0F;

struct Biome {
    std::uint32_t            seed = 1;
    std::vector<BiomeRecipe> recipes;
};

} // namespace engine::scene
