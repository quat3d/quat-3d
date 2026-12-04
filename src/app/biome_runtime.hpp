#pragma once

// Biome placement wiring for the `game` executable (app layer, not engine):
// finds the scene's biome (the first entity with a `biome` component),
// creates the BiomePlacePass on first use (a scene without one pays
// nothing) and adds the frame's placement work to the graph after the
// terrain (ROADMAP R14.4).

#include <cstdint>
#include <optional>
#include <string>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/renderer/biome_place_pass.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
struct TransferContext;
} // namespace engine::rhi
namespace engine::renderer {
class TerrainPass;
}
namespace engine::scene {
struct Biome;
}

namespace quat::app {

// A hash of everything placement reads from `biome`: changes whenever any
// recipe, the seed or a range does.
[[nodiscard]] std::uint64_t biome_generation(const engine::scene::Biome& biome);

class BiomeRuntime {
public:
    // References must outlive the runtime; `transfer` is used when the pass
    // is first created (inside add_to_graph).
    BiomeRuntime(const engine::rhi::Device& device, engine::rhi::GpuAllocator& allocator,
                 engine::rhi::PipelineCache& cache, const engine::rhi::TransferContext& transfer,
                 std::string shader_dir);

    // Once per frame, after the frame slot's fence wait and the terrain
    // pass: places the blocks around `camera` on `terrain`'s tiles (null: no
    // terrain, nothing placed).
    void add_to_graph(engine::rhi::RenderGraph& graph, const entt::registry& registry, const glm::vec3& camera,
                      const engine::renderer::TerrainPass* terrain, const glm::vec3& terrain_anchor);

    // The pass (null until a biome was first seen, or when it failed).
    [[nodiscard]] const engine::renderer::BiomePlacePass* pass() const { return pass_ ? &*pass_ : nullptr; }

private:
    const engine::rhi::Device&                     device_;
    engine::rhi::GpuAllocator&                     allocator_;
    engine::rhi::PipelineCache&                    cache_;
    const engine::rhi::TransferContext&            transfer_;
    std::string                                    shader_dir_;
    std::optional<engine::renderer::BiomePlacePass> pass_;
    bool                                           create_failed_ = false;
    std::string                                    last_error_;
};

} // namespace quat::app
