#pragma once

// Biome placement blocks (ROADMAP R14.4): which (block, recipe) jobs the GPU
// placement pass (renderer/biome_place_pass.hpp) keeps resident around the
// camera, in what order it places them, and which of them fit the instance
// budget. Pure CPU logic, no GPU: tests/scene/biome_blocks_test.cpp.
//
// Terrain tiles are kilometres wide, so whole-tile placement of a dense
// recipe would hold millions of instances; placement instead runs on
// world-aligned square blocks (k_biome_block_m) within each recipe's
// `range_m` of the camera, as Horizon Zero Dawn's placement runs per layer
// within a distance of the camera (van Muijden, "GPU-Based Procedural
// Placement in Horizon Zero Dawn", GDC 2017). A block owns the candidates in
// its half-open square, so blocks partition the world like tiles do and a
// block's placements are exactly biome_place_tile's over that square.
//
// Residency: a block joins when its square comes within `range_m` of the
// camera and leaves beyond `range_m + k_biome_block_hysteresis_m`, so a
// camera hovering at the range edge does not churn blocks. That makes the
// resident set depend on the camera's path, not only on where it is: blocks
// in the hysteresis band are there if the camera came from their side. What
// the path cannot change is the set *within range* — and admission orders
// every in-range job before every band job, so the in-range jobs admitted
// under the budget are a function of the camera position alone
// (BiomeBlocks.TwoCameraPathsSettleToTheSameInRangeSet).
//
// Order: in range first, then nearer, then higher priority, then recipe
// index, then block z, then block x. Admission takes the longest prefix of
// that order whose jobs are all counted and whose chunks fit the budget: when
// the next job does not fit, it and every later one are dropped — the
// farthest blocks and lowest priorities go first — with a warning once.
// Two budgets apply: the placement pool's chunks (one per
// k_biome_chunk_instances placements), and the draw arena's (R14.4 PR 3,
// renderer/biome_arena.hpp: one per k_biome_chunk_instances placements of
// each part of the recipe's model, so a job charges its chunks times its
// recipe's part count).

#include <compare>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/scene/biome.hpp"

namespace engine::scene {

inline constexpr float         k_biome_block_m = 128.0F;
inline constexpr float         k_biome_block_hysteresis_m = 64.0F;
inline constexpr std::uint32_t k_biome_chunk_instances = 1024; // instances per pool chunk

struct BiomeJobKey {
    glm::ivec2    block{0, 0};
    std::uint32_t recipe = 0;
    friend auto operator<=>(const BiomeJobKey& a, const BiomeJobKey& b) {
        if (auto c = a.recipe <=> b.recipe; c != 0) return c;
        if (auto c = a.block.y <=> b.block.y; c != 0) return c;
        return a.block.x <=> b.block.x;
    }
    friend bool operator==(const BiomeJobKey&, const BiomeJobKey&) = default;
};

// A resident terrain tile as the planner sees it (renderer::TerrainHeightTile
// reduced to what decides whether a block's placement is still valid).
struct BiomeTileRef {
    glm::vec2     origin_xz{0.0F};
    float         size_m = 0.0F;
    std::uint64_t revision = 0;
};

struct BiomeJob {
    BiomeJobKey   key;
    bool          in_range = false;
    float         distance = 0.0F;     // camera to the block's square, metres
    std::uint64_t signature = 0;       // the tiles under the block and its reach
    std::optional<std::uint32_t> count; // placements, once counted for `signature`
    bool          admitted = false;
    [[nodiscard]] std::uint32_t chunks() const {
        return count ? (*count + k_biome_chunk_instances - 1) / k_biome_chunk_instances : 0;
    }
};

// The world XZ square of a block: [min, max).
[[nodiscard]] glm::vec2 biome_block_min(glm::ivec2 block);

// Distance from `point` to a block's square (0 inside).
[[nodiscard]] float biome_block_distance(glm::ivec2 block, glm::vec2 point);

class BiomeBlockPlanner {
public:
    struct Config {
        std::uint32_t budget_chunks = 2048; // 64 MiB of 32-byte instances
        // Draw arena chunks (renderer/biome_arena.hpp); UINT32_MAX: no limit.
        std::uint32_t arena_budget_chunks = UINT32_MAX;
    };

    BiomeBlockPlanner() = default;
    explicit BiomeBlockPlanner(Config config) : config_(config) {}

    // Once per frame: residency around `camera_xz` (hysteresis), the tiles'
    // signatures (a job whose tiles changed loses its count), the order and
    // admission. `generation` identifies the biome's content: when it changes
    // every job is recounted. Returns true when the admitted set changed.
    // `recipe_parts[i]` is the part count of recipe i's model (what each of
    // its pool chunks costs in arena chunks); missing entries count 0.
    bool update(const Biome& biome, std::uint64_t generation, glm::vec2 camera_xz,
                std::span<const BiomeTileRef> tiles, std::span<const std::uint32_t> recipe_parts = {});

    // The jobs in order (admitted ones form a prefix).
    [[nodiscard]] std::span<const BiomeJob> jobs() const { return jobs_; }

    // Records a job's count for the signature it was counted with (ignored
    // when the job left or its tiles changed since).
    void set_count(const BiomeJobKey& key, std::uint64_t signature, std::uint32_t count);

    // Jobs dropped by the budget at the last update (counted, not admitted).
    [[nodiscard]] std::uint32_t dropped() const { return dropped_; }
    // Chunks the admitted jobs take (pool, arena).
    [[nodiscard]] std::uint32_t admitted_chunks() const { return admitted_chunks_; }
    [[nodiscard]] std::uint32_t admitted_arena_chunks() const { return admitted_arena_chunks_; }
    [[nodiscard]] const Config& config() const { return config_; }
    // Changes the arena budget (from the next update).
    void set_arena_budget(std::uint32_t chunks) { config_.arena_budget_chunks = chunks; }

private:
    Config                config_{};
    std::uint64_t         generation_ = 0;
    bool                  has_generation_ = false;
    std::vector<BiomeJob> jobs_;
    std::uint32_t         dropped_ = 0;
    std::uint32_t         admitted_chunks_ = 0;
    std::uint32_t         admitted_arena_chunks_ = 0;
    bool                  warned_budget_ = false;
    bool                  warned_arena_ = false;
};

// The tiles' signature over the square [lo, hi): a hash of the (origin,
// revision) of every tile overlapping it, so a tile arriving, leaving or
// changing under a job invalidates it.
[[nodiscard]] std::uint64_t biome_tiles_signature(std::span<const BiomeTileRef> tiles, glm::vec2 lo, glm::vec2 hi);

// How far beyond its block a job reads the ground: the largest competitor
// clearance of the biome (biome_clearance).
[[nodiscard]] float biome_reach(const Biome& biome);

} // namespace engine::scene
