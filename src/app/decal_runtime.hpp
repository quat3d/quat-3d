#pragma once

// Decal wiring for the `game` executable (ROADMAP R24.1; app layer, not
// engine): gathers the scene's Decal components each frame, selects and
// orders them (engine/renderer/decal.hpp), resolves their textures
// (DecalTextures) and declares each frame slot's DecalPass between the
// GBuffer writers and the wet surfaces. The passes and the texture cache
// are created on first use, so a scene without decals pays nothing. A decal
// draws only once every texture it names has loaded (and fits the frame's
// texture table); until then it is skipped, never drawn untextured.
// R24.2: add_cluster_cull bins the same decals into the frame's light
// clusters for the transparent pass.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/renderer/decal.hpp"
#include "engine/renderer/decal_cache.hpp"
#include "engine/renderer/decal_pass.hpp"
#include "engine/renderer/decal_textures.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
struct TransferContext;
} // namespace engine::rhi

namespace quat::app {

class DecalRuntime {
public:
    // References must outlive the runtime; `transfer`'s pool must too (the
    // texture cache uploads through it every frame a load finishes).
    // Texture paths are confined to `project_root`, with `engine_root` (the
    // data root) as the fallback for built-in decals.
    DecalRuntime(const engine::rhi::Device& device, engine::rhi::GpuAllocator& allocator,
                 engine::rhi::PipelineCache& cache, const engine::rhi::TransferContext& transfer,
                 std::string shader_dir, std::uint32_t frames_in_flight,
                 const std::filesystem::path& project_root,
                 const std::filesystem::path& engine_root);

    // Once per frame, after every opaque GBuffer writer. `slot` is the frame
    // in flight (its previous use has finished); `view_proj` /
    // `inv_view_proj` the jittered matrices the GBuffer was drawn with.
    // Points `gbuffer.normal` at the decals' normal target when it draws.
    void add_to_graph(engine::rhi::RenderGraph& graph, std::uint32_t slot,
                      const entt::registry& registry, engine::renderer::GBufferTargets& gbuffer,
                      VkExtent2D extent, const glm::mat4& view_proj, const glm::mat4& inv_view_proj,
                      const glm::vec3& camera);

    // R24.2: after the light cull, the decals of this frame's add_to_graph
    // binned into `lights`' clusters, for the forward passes (none when it
    // drew nothing or the clusters are missing).
    [[nodiscard]] engine::renderer::ClusteredDecals
    add_cluster_cull(engine::rhi::RenderGraph& graph, std::uint32_t slot,
                     const engine::renderer::ClusteredLights& lights);

    // Frames a texture may go unreferenced before it is evicted (default
    // DecalTextures::k_default_evict_frames; tests shorten it).
    void set_texture_evict_after_frames(std::uint64_t frames) {
        evict_after_ = frames;
        if (textures_) textures_->set_evict_after_frames(frames);
    }
    // GPU records cached for the live decals (tests, debug stats).
    [[nodiscard]] std::size_t cached_records() const { return gpu_cache_.size(); }
    // Decals drawn by the last frame (debug stats).
    [[nodiscard]] std::uint32_t drawn() const { return drawn_; }
    // Decals the last frame skipped because a texture was loading, failed or
    // did not fit.
    [[nodiscard]] std::uint32_t skipped() const { return skipped_; }
    // Whether a decal texture is still loading (pending work for a capture).
    [[nodiscard]] bool loading() const { return textures_ && textures_->loading(); }
    // Blocks until every texture load started so far has finished and been
    // uploaded (tests, tools).
    void wait_for_textures() {
        if (textures_) (void)textures_->wait();
    }

private:
    const engine::rhi::Device&          device_;
    engine::rhi::GpuAllocator&          allocator_;
    engine::rhi::PipelineCache&         cache_;
    const engine::rhi::TransferContext& transfer_;
    std::string                         shader_dir_;
    std::optional<engine::renderer::DecalTextures> textures_;
    std::vector<std::optional<engine::renderer::DecalPass>> passes_; // per frame slot
    bool                                failed_ = false; // creation failed: decals stay off
    std::filesystem::path               project_root_;
    std::filesystem::path               engine_root_;
    engine::renderer::DecalGpuCache               gpu_cache_;  // per-entity records (#469)
    std::vector<engine::renderer::DecalCandidate> candidates_; // per-frame scratch
    std::vector<entt::entity>                     entities_;   // parallel to candidates_
    std::vector<engine::renderer::DecalGpu>       list_;       // draw order
    std::uint32_t                       drawn_ = 0;
    std::uint32_t                       skipped_ = 0;
    bool                                warned_overflow_ = false;
    std::optional<std::uint64_t>        evict_after_;
};

} // namespace quat::app
