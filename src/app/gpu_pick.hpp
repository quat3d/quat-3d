#pragma once

// render.pick over GPU-sourced draws (ROADMAP R14.4): the biome arena's
// records have no CPU owners, so the pick snapshots which placement each
// arena chunk held when it was recorded, and resolves a pick id past the
// CPU instances into that placement once the readback lands. No remote
// types (the player links it too).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/draw_batching.hpp"

namespace quat::app {

// The GPU-sourced draws' pick ids (R14.4: the biome arena's records): what
// each arena chunk held when the pick was recorded, so the answer, read back
// frames later, names the placement the frame showed. A record's id is the
// list's instance count + its index + 1 (MeshPass pick_base).
struct GpuPickChunk {
    bool          used = false;
    std::uint32_t recipe = 0;
    glm::ivec2    block{0, 0};
    std::uint32_t part = 0;
    std::uint32_t chunk = 0; // its index among its job's chunks
};
struct GpuPickTable {
    std::uint32_t              object = engine::renderer::PickOwner::none; // the biome entity
    std::uint32_t              chunk_records = 0;                          // records per chunk
    std::vector<GpuPickChunk>  chunks;                                     // by arena chunk
    std::vector<std::string>   recipe_names;
};

// A biome placement under the pixel.
struct BiomePickHit {
    std::uint32_t recipe = 0;
    std::string   name;
    glm::ivec2    block{0, 0};
    // Its index among its block's placements: the placement pass writes a
    // job's placements in lattice order (a per-segment exclusive scan plus
    // the CPU's prefix, biome_place_pass.hpp) and the expansion keeps each
    // index, so this is the placement's rank in lattice order, stable while
    // the recipe and the ground are.
    std::uint32_t placement = 0;
    std::uint32_t part = 0;      // the model part drawn there
};

// The answer for pick id `id` past the list's `owners` CPU instances, from
// `table` (nullopt when it names no record of it).
[[nodiscard]] std::optional<BiomePickHit> resolve_gpu_pick(std::uint32_t id, std::size_t owners,
                                                           const GpuPickTable& table);

} // namespace quat::app
