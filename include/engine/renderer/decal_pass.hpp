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
// Owned per frame slot (DeferredFrame), so its buffers and descriptor sets
// are rewritten only after the slot's fence.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/decal.hpp"
#include "engine/renderer/mesh_pass.hpp" // GBufferTargets
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"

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

private:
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
};

} // namespace engine::renderer
