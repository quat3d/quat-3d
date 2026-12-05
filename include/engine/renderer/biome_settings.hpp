#pragma once

// Render settings of the GPU biome placement (ROADMAP R14.4): the draw
// arena's size (renderer/biome_arena.hpp).

#include <cstdint>

namespace engine::renderer {

struct BiomeSettings {
    // Arena capacity in part-instances (one placement of a recipe whose model
    // has N parts takes N), rounded up to whole chunks of 1024. 112 bytes
    // each: the default is 56 MiB. When the placements around the camera need
    // more, the farthest blocks and lowest-priority recipes are dropped.
    static constexpr int k_max_arena_instances = 1 << 22; // 448 MiB
    int arena_instances = 1 << 19;

    // The capacity in arena chunks of `chunk_instances` part-instances.
    [[nodiscard]] std::uint32_t arena_chunks(std::uint32_t chunk_instances) const {
        const auto n = static_cast<std::uint32_t>(
            arena_instances < 0 ? 0 : (arena_instances > k_max_arena_instances ? k_max_arena_instances : arena_instances));
        return (n + chunk_instances - 1) / chunk_instances;
    }
};

} // namespace engine::renderer
