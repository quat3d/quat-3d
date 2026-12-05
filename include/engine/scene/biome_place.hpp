#pragma once

// Biome placement — the CPU reference (ROADMAP R14.4; engine/scene/biome.hpp).
//
// A recipe's candidates sit on a world-space lattice of square cells, one
// candidate per cell, cell size 1 / sqrt(density). Each candidate is jittered
// inside its cell, keeping half the recipe's min_spacing from the cell's
// edges, so two candidates are never closer than min(min_spacing, cell)
// ("jittered grid" stratified sampling with a margin; Cook, "Stochastic
// Sampling in Computer Graphics", ACM TOG 5(1), 1986). Its randomness comes
// from one PCG hash of (seed, recipe key, cell x, cell z): pcg4d of Jarzynski
// & Olano, "Hash Functions for GPU Rendering", JCGT 9(3), 2020, which the GPU
// pass evaluates identically. A candidate is kept when a uniform draw falls
// below its weight: the product of the recipe's rules over the ground under
// it, times its clustering noise (density-driven placement as in van
// Muijden, "GPU-Based Procedural Placement in Horizon Zero Dawn", GDC 2017).
//
// Competition (biome.hpp): a candidate whose own rules keep it is still
// rejected when a kept-by-its-rules candidate of a higher-priority recipe
// lies within that recipe's clearance. The competitor's ground comes from
// whichever resident tile holds it, so the result is the same whichever tile
// asks; a candidate whose competitors stand on a tile that is not resident is
// `pending` (not placed, not rejected) until that tile streams in.
//
// A candidate belongs to the tile whose half-open square [origin, origin +
// size) holds it, so each lands in exactly one tile, and its position, hash
// and draws depend only on its cell: adjacent tiles agree on their shared
// edge. Only arithmetic with fixed results is used (+ - * /, sqrt, integer
// hashing, the deterministic sincos of scatter), compiled without
// floating-point contraction: placements are bit-identical on every platform.

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "engine/scene/biome.hpp"

namespace engine::terrain {
struct Heightmap;
}

namespace engine::scene {

// One resident terrain tile: its heights (and fields, on vista tiles), with
// texel (0, 0) at world `origin` (y: the terrain anchor's height, added to
// the map's heights, so the height rules read world heights).
struct BiomeGround {
    const terrain::Heightmap* map = nullptr;
    glm::vec3                 origin{0.0F};
};

struct BiomePlacement {
    std::uint32_t recipe = 0; // index into Biome::recipes
    glm::vec3     position{0.0F};
    glm::quat     rotation{1.0F, 0.0F, 0.0F, 0.0F};
    float         scale = 1.0F;
};

// The ground under one candidate, as the rules read it.
struct BiomeGroundSample {
    float     height = 0.0F;
    glm::vec3 normal{0.0F, 1.0F, 0.0F};
    glm::vec4 fields{0.0F}; // flow, deposition, wear, curvature (0..1)
    bool      has_fields = false;
};

// pcg4d (Jarzynski & Olano 2020).
[[nodiscard]] glm::uvec4 biome_pcg4d(glm::uvec4 v);

// The recipe's key in the hash: FNV-1a of its name (so reordering or adding
// recipes keeps every other recipe's placements), or its index when unnamed.
[[nodiscard]] std::uint32_t biome_recipe_key(const BiomeRecipe& recipe, std::uint32_t index);

// The recipe's cell size in metres: 1 / sqrt(density), at most 10 km.
[[nodiscard]] float biome_cell_size(const BiomeRecipe& recipe);

// The weight of a candidate at world XZ `xz` on `ground`: the product of the
// recipe's rules and its clustering noise, in [0, 1].
[[nodiscard]] float biome_weight(const BiomeRecipe& recipe, std::uint32_t seed,
                                 std::uint32_t key, glm::vec2 xz, const BiomeGroundSample& ground);

// The ground of `tile` at world XZ `xz` (bilinear heights and fields,
// central-difference normal).
[[nodiscard]] BiomeGroundSample biome_sample_ground(const BiomeGround& tile, glm::vec2 xz);

struct BiomeTileStats {
    std::uint32_t candidates = 0; // cells whose candidate falls in the tile
    std::uint32_t kept = 0;
    std::uint32_t suppressed = 0; // kept by its rules, rejected by a higher-priority recipe
    std::uint32_t pending = 0;    // needs a competitor on a tile that is not resident
};

// The recipe's clearance as placement applies it: clearance_m, at most
// k_biome_clearance_cells of its cells; 0 when it suppresses nothing.
[[nodiscard]] float biome_clearance(const BiomeRecipe& recipe);

// At most how many competitor cells one candidate of recipe `index` reads
// (the higher-priority recipes' clearance discs, 49 cells each at most).
[[nodiscard]] std::uint32_t biome_contest_cells(const Biome& biome, std::uint32_t index);

// A half-open world XZ rectangle [min, max).
struct BiomeRect {
    glm::vec2 min{-1.0e30F};
    glm::vec2 max{1.0e30F};
};

// Appends recipe `index`'s placements on `tile` to `out`, in cell order
// (z-major, then x), keeping only candidates inside `clip`. Competitors are
// looked up on `tile` and the tiles of `world` (the resident tiles; `tile`
// may be among them). Nothing for a disabled recipe or a tile without
// heights.
BiomeTileStats biome_place_tile(const Biome& biome, std::uint32_t index, const BiomeGround& tile,
                                std::vector<BiomePlacement>& out, const BiomeRect& clip = {},
                                std::span<const BiomeGround> world = {});

// An upper bound on the lattice cells biome_place_tile visits for recipe
// `index` on the part of `tile` inside `clip` ((w / cell + 2) x (h / cell +
// 2), 0 for a disabled recipe or an empty area): for bounding the work
// before running it.
[[nodiscard]] double biome_candidate_estimate(const Biome& biome, std::uint32_t index,
                                              const BiomeGround& tile, const BiomeRect& clip = {});

} // namespace engine::scene
