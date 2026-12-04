#pragma once

// DecalPass — deferred box-projected decals written into the GBuffer
// (ROADMAP R24.1; the record and CPU reference are in decal.hpp).
//
// Two compute passes after every opaque GBuffer writer (meshes, terrain,
// grass) and before the wet surfaces, GTAO, SSR and the lighting:
//   decal_cull   one thread per decal: frustum and distance cull, the
//                pixel rectangle and depth range of the box (decal_cull.slang);
//   decal_apply  one 16x16 workgroup per screen tile: bins the culled decals
//                into the tile (a bit per decal, in draw order) and applies
//                them per pixel — albedo, normal, roughness, metallic per
//                the decal's channel mask (decal_apply.slang).
// The decals' textures are bound as an array of sampled images indexed by
// slot (DecalTextures supplies the views). The pass needs the device's
// shaderSampledImageArrayDynamicIndexing and storage access to the GBuffer
// formats; create() fails without them and the frame draws no decals.
//
// R24.2: add_cluster_cull then bins the same decals into R10.1's light
// clusters (decal_cluster_cull.slang) for the forward passes, which apply
// them to transparent and glass surfaces (lib/forward_decal.slang).
//
// Owned per frame slot (DeferredFrame), so its buffers and descriptor sets
// are rewritten only after the slot's fence.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/decal.hpp"
#include "engine/renderer/light_cull_pass.hpp" // ClusteredLights
#include "engine/renderer/mesh_pass.hpp" // GBufferTargets
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/rhi/shader_reflection.hpp" // DescriptorBinding

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

namespace detail {
struct ComputeKernel;
}

struct DecalPassInputs {
    // The frame's decals in draw order (select_decals); at most
    // decal_max_count are drawn.
    std::span<const DecalGpu> decals{};
    // Texture slot -> image view (shader-read-only layout), at most
    // decal_max_textures; a null view samples a 1x1 white stand-in.
    std::span<const VkImageView> textures{};
    glm::mat4  view_proj{1.0F};     // jittered, as the GBuffer was drawn
    glm::mat4  inv_view_proj{1.0F};
    glm::vec3  camera{0.0F};
    VkExtent2D extent{};
};

// One frame's decals binned into the light clusters (DecalPass::add_cluster_cull),
// as a forward pass binds them. Default = none: the pass binds a stand-in and
// applies no decal.
struct ClusteredDecals {
    VkDeviceAddress decals = 0;  // DecalGpu[], draw order
    VkDeviceAddress bounds = 0;  // DecalBoundsGpu[] (z: the distance fade)
    VkDeviceAddress grid = 0;    // uint2 (offset, count) per cluster
    VkDeviceAddress indices = 0; // uint decal indices
    VkDeviceSize    decals_size = 0;
    VkDeviceSize    bounds_size = 0;
    VkDeviceSize    grid_size = 0;
    VkDeviceSize    indices_size = 0;
    VkSampler       sampler = VK_NULL_HANDLE;
    // decal_max_textures views (a white stand-in in unused slots), owned by
    // the DecalPass until its next add_to_graph.
    std::span<const VkImageView> textures{};
    rhi::ResourceHandle bounds_handle{}; // GPU-written (the decals are host-written)
    rhi::ResourceHandle grid_handle{};
    rhi::ResourceHandle indices_handle{};
    std::uint32_t       count = 0; // decals in the list (0: none)

    [[nodiscard]] bool valid() const { return count > 0 && grid_handle.valid(); }
};

// lib/forward_decal_set.slang's `g_fdecal` ParameterBlock as a forward
// pass's shader reflects it (#435): the descriptor set Slang gave it and the
// binding of each member, in ForwardDecalSlot order. No slot is hard-coded.
enum ForwardDecalSlot : std::uint8_t {
    fdecal_decals, fdecal_bounds, fdecal_grid, fdecal_indices, fdecal_sampler, fdecal_textures,
    fdecal_slot_count
};
struct ForwardDecalLayout {
    std::uint32_t                                  set = 0;
    std::array<std::uint32_t, fdecal_slot_count>   slots{};
    std::vector<rhi::DescriptorBinding>            bindings; // for the set's layout
};
// Fails when the shader declares no such block, a member's type differs, the
// texture table does not hold decal_max_textures, or the block is not in
// `expected_set` (the set the pass's pipeline layout puts it in).
[[nodiscard]] std::expected<ForwardDecalLayout, core::Error>
forward_decal_layout(const rhi::ShaderReflection& reflection, VkShaderStageFlags stages,
                     std::uint32_t expected_set);
// Writes them; `fallback` stands in for every buffer when `decals` is empty
// (it is then never read) and `fallback_view` / `fallback_sampler` for the
// textures and sampler.
void write_forward_decal_descriptors(rhi::DescriptorBuffer& descriptor,
                                     const std::array<std::uint32_t, fdecal_slot_count>& slots,
                                     const ClusteredDecals& decals,
                                     VkDeviceAddress fallback, VkDeviceSize fallback_size,
                                     VkImageView fallback_view, VkSampler fallback_sampler);
// Declares a forward pass's reads of `decals` (no-op when invalid).
void read_clustered_decals(rhi::RenderGraph::PassBuilder& pass, const ClusteredDecals& decals);

class DecalPass {
public:
    [[nodiscard]] static std::expected<DecalPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const rhi::TransferContext& transfer, const std::string& cooked_shader_dir);

    DecalPass();
    ~DecalPass();
    DecalPass(DecalPass&&) noexcept;
    DecalPass& operator=(DecalPass&&) noexcept;
    DecalPass(const DecalPass&) = delete;
    DecalPass& operator=(const DecalPass&) = delete;

    // False for a default-constructed pass (creation failed: no decals).
    [[nodiscard]] bool valid() const { return device_ != nullptr; }

    // Declares the cull and apply passes when `in` has decals: rewrites
    // `gbuffer`'s albedo and material in place, writes the normal to a new
    // target and points `gbuffer.normal` at it. Returns false (nothing
    // declared, the GBuffer stays as drawn) without decals. The buffers and
    // descriptor sets live until the next call.
    [[nodiscard]] std::expected<bool, core::Error>
    add_to_graph(rhi::RenderGraph& graph, GBufferTargets& gbuffer, const DecalPassInputs& in);

    // R24.2: bins the decals of this graph's add_to_graph into `lights`'
    // clusters (the same froxels: call after LightCullPass::add_to_graph) and
    // returns them for the forward passes. None (default) when add_to_graph
    // declared nothing in this graph or there are no clusters. The buffers
    // live until the next add_to_graph.
    [[nodiscard]] std::expected<ClusteredDecals, core::Error>
    add_cluster_cull(rhi::RenderGraph& graph, const ClusteredLights& lights);

private:
    // The cluster-cull kernel and its buffers (create()).
    [[nodiscard]] std::expected<void, core::Error> create_clusters(rhi::PipelineCache& cache,
                                                                   const std::string& dir);

    const rhi::Device* device_ = nullptr;    // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning
    // The descriptor buffers reference this table: it is loaded into the
    // heap so moving the pass never leaves them pointing at a moved-from copy.
    std::unique_ptr<rhi::DescriptorBufferFunctions> fns_;
    std::unique_ptr<detail::ComputeKernel> cull_;
    std::unique_ptr<detail::ComputeKernel> apply_;
    rhi::Sampler          sampler_;  // trilinear, anisotropic, clamp to edge
    rhi::GpuImage         white_;    // 1x1 stand-in for unused texture slots
    rhi::ImageView        white_view_;
    rhi::GpuBuffer        constants_; // DecalFrameConstants (host visible)
    rhi::GpuBuffer        decals_;    // DecalGpu x decal_max_count (host visible)
    rhi::GpuBuffer        bounds_;    // DecalBoundsGpu x decal_max_count (device local)
    rhi::DescriptorBuffer cull_set_;
    rhi::DescriptorBuffer apply_set_;

    // R24.2 clustered decals (decal_cluster_pass.cpp).
    std::unique_ptr<detail::ComputeKernel> cluster_;
    rhi::GpuBuffer        grid_;    // uint2 x cluster_count (device local)
    rhi::GpuBuffer        indices_; // uint x max_cluster_decal_indices (device local)
    rhi::GpuBuffer        masks_;   // uint x cluster_count x (mask words + 2) (device local)
    std::unique_ptr<detail::ComputeKernel> offsets_;
    std::unique_ptr<detail::ComputeKernel> pack_;
    rhi::DescriptorBuffer cluster_set_;
    rhi::DescriptorBuffer offsets_set_;
    rhi::DescriptorBuffer pack_set_;
    std::array<VkImageView, decal_max_textures> views_{}; // this frame's texture table
    // What this frame's add_to_graph declared (count 0: nothing).
    rhi::RenderGraph*     frame_graph_ = nullptr;
    rhi::ResourceHandle   frame_bounds_{};
    std::uint32_t         frame_count_ = 0;
};

} // namespace engine::renderer
