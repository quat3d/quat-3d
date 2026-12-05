#pragma once

// Biome placement wiring for the `game` executable (app layer, not engine):
// finds the scene's biome (the first entity with a `biome` component),
// creates the BiomePlacePass and BiomeArena on first use (a scene without one
// pays nothing), adds the frame's placement and expansion work to the graph
// before the instanced draws, and appends the placements' draws to the
// frame's opaque and shadow lists (ROADMAP R14.4).

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "app/gpu_pick.hpp"
#include "engine/renderer/biome_arena.hpp"
#include "engine/renderer/biome_place_pass.hpp"
#include "engine/renderer/biome_settings.hpp"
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

    // Once per frame, after the frame slot's fence wait and `lod`'s
    // begin_frame, before the instanced draw passes: places the blocks
    // around `camera` on `terrain`'s tiles (null: no terrain, nothing placed)
    // and expands the placed ones into the draw arena (sized by `settings`),
    // keying their LOD history slots in `lod`.
    // `wind` is the frame's foliage wind (the bending recipes' placements
    // follow it) and `tuning` the foliage settings their bend is scaled by.
    void add_to_graph(engine::rhi::RenderGraph& graph, const entt::registry& registry, const glm::vec3& camera,
                      const engine::renderer::TerrainPass* terrain, const glm::vec3& terrain_anchor,
                      const engine::renderer::BiomeSettings& settings, engine::renderer::LodSlots& lod,
                      const engine::renderer::FoliageWindInput& wind,
                      const engine::renderer::FoliageWindTuning& tuning);

    // After add_to_graph: this frame's placement draws, appended to the
    // frame's lists (after their CPU instances).
    void append_draws(engine::renderer::InstancedDrawList& opaque, engine::renderer::InstancedDrawList& shadow) const;

    // What this frame's arena records are, for a pick recorded this frame
    // (render.pick names the biome placement it hits).
    [[nodiscard]] GpuPickTable pick_table() const;

    // The passes (null until a biome was first seen, or when one failed).
    [[nodiscard]] const engine::renderer::BiomePlacePass* pass() const { return pass_ ? &*pass_ : nullptr; }
    [[nodiscard]] const engine::renderer::BiomeArena* arena() const { return arena_ ? &*arena_ : nullptr; }
    // Enabled recipes of the current biome with a model set that has not
    // resolved into drawable parts (failed, loading, or only transparent parts).
    [[nodiscard]] std::uint32_t unresolved() const { return unresolved_; }

private:
    const engine::rhi::Device&                     device_;
    engine::rhi::GpuAllocator&                     allocator_;
    engine::rhi::PipelineCache&                    cache_;
    const engine::rhi::TransferContext&            transfer_;
    std::string                                    shader_dir_;
    std::optional<engine::renderer::BiomePlacePass> pass_;
    std::optional<engine::renderer::BiomeArena>     arena_;
    bool                                           create_failed_ = false;
    std::string                                    last_error_;
    std::string                                    last_arena_error_;
    // This frame's recipes as the arena draws them, and its graph handle.
    std::vector<engine::renderer::BiomeArenaRecipe> recipes_;
    engine::rhi::ResourceHandle                     arena_handle_{};
    engine::renderer::GpuInstanceWind               wind_{};
    std::uint32_t                                   unresolved_ = 0;
    std::uint32_t                                   owner_ = 0xFFFFFFFFU; // the biome entity
    std::vector<std::string>                        recipe_names_;
    std::vector<std::string>                        warned_transparent_;
};

} // namespace quat::app
