#pragma once

// Private: the vista erosion blocks (vista_synth.hpp "Erosion blocks") on the
// CPU — eroded once each and kept in a small process-wide cache, so the 4
// tiles around a block's centre (and a streamed window) share it.

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "engine/terrain/generator.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"

namespace engine::terrain::detail {

struct ErosionBlock {
    VistaBlockLayout   layout{};
    glm::ivec2         centre{0, 0}; // world texel lattice index of its centre
    std::vector<float> eroded;       // block_resolution², metres
    std::vector<float> water;        // block_resolution², water depth after the last step, m
};

// Pre-erosion height of every texel of the block centred on lattice index
// `centre` (row-major, block_resolution²).
[[nodiscard]] std::vector<float> vista_block_base(const TerrainParams& params,
                                                  const WorldMap& world, glm::ivec2 centre,
                                                  const VistaBlockLayout& layout);

// The eroded block centred on `centre`, from the cache or built on the
// calling thread (concurrent requests for one block wait for one build).
// Null when `cancel` stopped the build.
[[nodiscard]] std::shared_ptr<const ErosionBlock>
vista_block(const TerrainParams& params, const std::shared_ptr<const WorldMap>& world,
            glm::ivec2 centre, const std::atomic<bool>* cancel);

void clear_vista_block_cache();

} // namespace engine::terrain::detail
