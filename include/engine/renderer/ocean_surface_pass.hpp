#pragma once

// OceanSurfacePass — draws the FFT ocean's surface (ROADMAP R16.1) over the
// opaque scene, after the atmospherics composite and before the
// transparents.
//
// Per frame: the CDLOD patches around the eye (engine/renderer/ocean_lod.hpp)
// go to a per-slot buffer; a transfer pass snapshots the opaque HDR and depth
// (what the water refracts and reflects in screen space); one instanced draw
// (ocean_surface.slang) shades the water and writes depth and velocity, so
// transparents, particles and precipitation behind the surface are hidden by
// it and TAA reprojects it with the camera.
//
// One instance per frame in flight: its buffers and snapshots are rewritten
// each frame.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/media_frame.hpp"
#include "engine/renderer/ocean_lod.hpp"
#include "engine/renderer/ocean_sim_pass.hpp"
#include "engine/renderer/radiance_cache.hpp"
#include "engine/renderer/velocity.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
struct TransferContext;
} // namespace engine::rhi

namespace engine::renderer::detail {
class MediaBinding;
class GiBinding;
}

namespace engine::renderer {

// Mirrors OceanSurfaceFrame in ocean_surface.slang (std140).
struct OceanSurfaceFrameGpu {
    glm::mat4 view_proj{1.0F};
    glm::mat4 inv_view_proj{1.0F};
    glm::mat4 prev_view_proj{1.0F}; // last frame's unjittered, relative to this frame's eye
    glm::vec4 eye{0.0F};
    glm::vec4 lod{0.0F};
    std::array<glm::vec4, 3> cascade{};
    glm::vec4 sun_dir{0.0F};
    glm::vec4 sun_color{0.0F};
    glm::vec4 ambient{0.0F};
    glm::vec4 absorption{0.0F};
    glm::vec4 scattering{0.0F};
    glm::vec4 screen{0.0F};
    glm::vec4 flags{0.0F};
    glm::vec4 jitter{0.0F}; // xy this frame's jitter in NDC (removed from velocity)
    // The interaction foam map (R16.3; flags.z = 1 when bound): xy its lower
    // corner relative to the eye (m), z 1 / its size (m).
    glm::vec4 wake{0.0F};
};
static_assert(sizeof(OceanSurfaceFrameGpu) == 416, "must match ocean_surface.slang");

// The water's look (the Ocean component's look fields).
struct OceanLook {
    glm::vec3 absorption{0.40F, 0.075F, 0.035F};
    glm::vec3 scattering{0.004F, 0.010F, 0.012F};
    float     subsurface = 1.0F;
    float     foam = 1.0F;
    float     roughness = 0.03F;
    float     wake_foam = 1.0F; // gain on the interaction foam map (R16.3), 0..4
};

struct OceanWakeOutput;

struct OceanSurfaceInputs {
    const OceanSimOutput* sim = nullptr;   // this frame's textures (required)
    const OceanWakeOutput* wake = nullptr; // this frame's interaction foam (R16.3), if any
    glm::dvec3 eye{0.0};                   // world camera position
    float      sea_level = 0.0F;
    float      wave_extent_m = 0.0F;       // bound on |displacement| (culling)
    glm::mat4  view_proj{1.0F};            // jittered, world space
    ViewMotion motion{};                   // velocity: last frame's view, this frame's jitter
    DirectionalLightParams light{};
    float      pre_exposure = 1.0F;
    IblViewSet ibl{};
    float      ibl_intensity = 1.0F;
    OceanLook  look{};
    OceanLodConfig lod{};
    bool       reflections = true;         // screen-space reflections of the opaque scene
    FrameMedia media{};
    // R15.2: the radiance cache's indirect light on the water column and
    // foam, and its normalisation of the sky's reflection (invalid: none).
    RadianceCacheView gi{};
};

// The eye-relative view-projection (eye at the origin) of a world one,
// computed in double precision.
[[nodiscard]] glm::mat4 eye_relative_view_proj(const glm::mat4& view_proj, const glm::dvec3& eye);

// The uv offset of cascade `c` for an eye at `eye_xz` (see OceanSimPass: uv =
// xz / patch + 0.5 / N), with the large part removed in double precision.
[[nodiscard]] glm::vec2 ocean_uv_offset(glm::dvec2 eye_xz, float patch_m, std::uint32_t resolution);

class OceanSurfacePass {
public:
    [[nodiscard]] static std::expected<OceanSurfacePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const rhi::TransferContext& transfer, const std::string& cooked_shader_dir);

    OceanSurfacePass();
    OceanSurfacePass(OceanSurfacePass&&) noexcept;
    OceanSurfacePass& operator=(OceanSurfacePass&&) noexcept;
    OceanSurfacePass(const OceanSurfacePass&) = delete;
    OceanSurfacePass& operator=(const OceanSurfacePass&) = delete;
    ~OceanSurfacePass();

    [[nodiscard]] bool valid() const { return pipeline_.handle() != VK_NULL_HANDLE; }

    // Draws the water into `hdr` (depth-tested against and writing `depth`)
    // and its motion into `velocity` (velocity.hpp: the camera's motion over
    // the displaced surface; the waves' own motion is left to TAA's
    // neighbourhood clamp).
    [[nodiscard]] std::expected<void, core::Error>
    add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle hdr, rhi::ResourceHandle velocity,
                 rhi::ResourceHandle depth, VkExtent2D extent, const OceanSurfaceInputs& in);

    // Patches drawn by the last add_to_graph.
    [[nodiscard]] std::uint32_t patch_count() const { return patch_count_; }

private:
    [[nodiscard]] std::expected<void, core::Error> ensure_snapshots(VkExtent2D extent);

    const rhi::Device* device_ = nullptr;    // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning
    // Behind pointers: set_ refers to both, and the pass moves.
    std::unique_ptr<rhi::DescriptorBufferFunctions> db_fns_;
    std::unique_ptr<rhi::DescriptorSetLayout> layout_;
    std::array<std::uint32_t, 22> slots_{}; // reflected bindings (ocean_surface_pass.cpp Slot)
    rhi::ManagedPipeline     pipeline_;
    rhi::DescriptorBuffer    set_;
    rhi::GpuBuffer           frame_;    // OceanSurfaceFrameGpu (host-visible)
    rhi::GpuBuffer           patches_;  // float4 per patch (host-visible)
    rhi::GpuBuffer           indices_;  // one patch's triangles
    rhi::Sampler             ocean_sampler_;
    rhi::Sampler             screen_sampler_;
    IblMaps                  fallback_ibl_;
    std::shared_ptr<detail::MediaBinding> media_;
    std::shared_ptr<detail::GiBinding>    gi_;
    rhi::GpuImage            scene_color_;
    rhi::ImageView           scene_color_view_;
    rhi::GpuImage            scene_depth_;
    rhi::ImageView           scene_depth_view_;
    rhi::GpuImage            wake_empty_;      // 1x1 zero R32F, bound without a wake map
    rhi::ImageView           wake_empty_view_;
    VkExtent2D               snapshot_extent_{0, 0};
    std::uint32_t            patch_count_ = 0;
};

} // namespace engine::renderer
