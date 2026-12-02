#pragma once

// LightingPass — deferred lighting (Phase 3, Slice 3.6).
//
// A fullscreen compute pass that consumes the GBuffer produced by MeshPass,
// applies the directional light, the clustered punctual lights (R10.1: each
// pixel loops only over its froxel's light list, built by LightCullPass) and
// image-based / flat ambient (lighting.slang), and writes a linear HDR colour
// image. The tonemap pass (3.7) reads that HDR image.
//
// R12: the sun is shadowed by the cascaded shadow map (ShadowPass) and a
// contact-shadow march through the depth buffer; GTAO (GtaoPass) occludes the
// ambient term with bent normals, multi-bounce and specular occlusion. All of
// it arrives through LightingOcclusion; the default lights without any.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/cloud_settings.hpp"
#include "engine/renderer/cloud_shadow_pass.hpp"
#include "engine/renderer/weather_surfaces.hpp"
#include "engine/weather/rain_occlusion.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/radiance_cache.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_ao_settings.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
}

namespace engine::renderer {

// Linear HDR colour target format the lighting pass writes (and tonemap reads).
inline constexpr VkFormat hdr_color_format = VK_FORMAT_R16G16B16A16_SFLOAT;

// Directional light parameters (xyz direction TO the light, colour + intensity,
// flat ambient used when the sky / IBL is off).
struct DirectionalLightParams {
    glm::vec4 direction{0.0F, 0.0F, 1.0F, 0.0F}; // xyz = direction TO light
    glm::vec4 color{1.0F, 1.0F, 1.0F, 1.0F};     // rgb colour, w intensity
    glm::vec4 ambient{0.03F, 0.03F, 0.03F, 0.0F};
};

[[nodiscard]] constexpr ContactShadowSettings no_contact_shadows() {
    ContactShadowSettings s;
    s.enabled = false;
    return s;
}

// Shadowing and ambient occlusion inputs of the lighting pass (R12). The
// default lights with neither: sun unshadowed, material occlusion only.
struct LightingOcclusion {
    CascadedShadows       shadows;  // ShadowPass output; invalid = unshadowed sun
    CsmSettings           csm;      // filtering, bias and the cascade debug view
    rhi::ResourceHandle   ao;       // GtaoPass output; invalid = material AO only
    GtaoSettings          gtao;     // bent normals / specular occlusion / multi-bounce
    ContactShadowSettings contact = no_contact_shadows();
    // The camera projection (unjittered; perspective only): linearises the
    // depth buffer for the contact-shadow march.
    glm::mat4             projection{1.0F};
    std::uint32_t         frame_index = 0; // rotates the filter noise for TAA
};

// Lighting terms tuned outside LightingOcclusion (RenderSettings::ibl). The
// sun-shadow filter and biases are CsmSettings (LightingOcclusion::csm).
// R13.2: what the lighting pass takes from precipitation. Under cover in the
// rain-occlusion map (RainOcclusionPass) the wet, puddle and snow layers fade
// out, so a porch stays dry; ripples ring the puddles while rain lands; a
// lightning flash adds a brief light from its direction and the lit cloud
// deck (an ambient boost), and brightens the sky.
struct PrecipitationLighting {
    rhi::ResourceHandle         occlusion{}; // invalid: nothing is under cover
    weather::RainOcclusionFrame frame{};
    float                       ripples = 0.0F; // 0..1, share of puddle cells struck per cycle
    float                       time_s = 0.0F;  // ripple clock (wrapped by the caller)
    glm::vec3                   flash_direction{0.0F, 1.0F, 0.0F}; // toward the flash
    float                       flash = 0.0F;   // brightness 0..1 this frame
};

struct LightingTuning {
    float ibl_intensity = 1.0F; // scales image-based ambient + reflections
    // Snowy surfaces (R13.1); default: none. Wet ground and puddles are not
    // applied here: WeatherGBufferPass writes them into the GBuffer before
    // GTAO and SSR (R14.1) and hands over `standing_water`.
    WeatherSurfaces weather{};
    // Cloud shadows on the sun (R13.1; CloudShadowPass output). Invalid: none.
    CloudShadowMap cloud_shadow{};
    // R21: multiple-scattering GGX energy (environment and punctual lights;
    // needs real IBL maps) and horizon occlusion of normal-mapped reflections.
    bool multiscatter = true;
    bool horizon_occlusion = true;
    // R21: SsrPass output (rgb radiance, a weight) replacing the environment
    // where screen-space rays hit; invalid = environment only.
    rhi::ResourceHandle reflections{};
    // R21: the HdriEnvironment cube; set (with the sky enabled) it is the
    // background (sky mode 3) instead of the procedural / atmosphere sky.
    VkImageView environment = VK_NULL_HANDLE;
    // R21: the HDRI's sun was clamped out of `environment` and became the
    // directional light; the background draws it back as an analytic disc
    // (angular diameter = the shadows' sun size) carrying the light's energy.
    bool hdri_sun_disc = false;
    PrecipitationLighting precipitation{}; // R13.2
    // R22.2.1: the HDR target's pre-exposure (photometry.hpp); every value
    // the pass writes is multiplied by it.
    float pre_exposure = 1.0F;
    // The pre-exposure of the HDR the reflections were traced in (the
    // previous frame's); divided out when they are sampled.
    float reflection_pre_exposure = 1.0F;
    // R27.4: the view radius (km) the sky-view LUT was computed from
    // (AtmospherePass::skyview_radius_km; 0 = the reference height).
    float skyview_radius_km = 0.0F;
    // R15: the radiance cache (ProbeVolume); where it covers a point, its
    // indirect diffuse light replaces the IBL / flat ambient irradiance.
    // Invalid: no GI.
    RadianceCacheView gi{};
    // R14.1: WeatherGBufferPass's share of standing water (it has already
    // written wet ground into the GBuffer). Water takes its dielectric
    // reflectance and its own specular occlusion from it. Invalid: no
    // standing water (the wet layer did not run).
    rhi::ResourceHandle standing_water{};
};

class LightingPass {
public:
    [[nodiscard]] static std::expected<LightingPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    LightingPass() = default;
    LightingPass(LightingPass&&) noexcept = default;
    LightingPass& operator=(LightingPass&&) noexcept = default;
    LightingPass(const LightingPass&) = delete;
    LightingPass& operator=(const LightingPass&) = delete;

    // Declare the HDR target and the lighting compute pass into `graph`, reading
    // `gbuffer` (including its depth). `inv_view_proj` and `camera_pos` let the
    // shader reconstruct each pixel's world position (for the specular view
    // vector). The descriptor buffer and constants are owned by the pass and
    // live until the next call, so the graph must be compiled + executed
    // before reuse.
    // `occlusion` carries the sun's cascaded shadows, contact shadows and GTAO.
    // `lights` is this frame's LightCullPass output (point/spot lights); the
    // default (invalid) set lights with the directional light + ambient only.
    // `atmosphere_skyview`/`atmosphere_transmittance` (Phase 11.1): when both
    // are set and the sky is enabled, the background uses the physically-based
    // sky-view LUT and the sun is transmittance-tinted; otherwise the
    // procedural sky (the clouds are drawn by the volumetrics, R13.4).
    // `tuning` holds the IBL scale.
    [[nodiscard]] std::expected<rhi::ResourceHandle, core::Error>
    add_to_graph(rhi::RenderGraph& graph, const GBufferTargets& gbuffer, VkExtent2D extent,
                 const DirectionalLightParams& light, const glm::mat4& inv_view_proj,
                 const glm::vec3& camera_pos, const LightingOcclusion& occlusion = {},
                 const ClusteredLights& lights = {}, bool enable_sky = false,
                 IblViewSet ibl = {}, VkImageView atmosphere_skyview = VK_NULL_HANDLE,
                 VkImageView atmosphere_transmittance = VK_NULL_HANDLE,
                 const LightingTuning& tuning = {});

private:
    // Descriptor slots of lighting.slang's resources, from reflection (in
    // the order of kResources in lighting_pass.cpp).
    static constexpr std::size_t k_slot_count = 33;

    const rhi::Device* device_    = nullptr;   // non-owning
    rhi::GpuAllocator* allocator_ = nullptr;   // non-owning

    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout       layout_;
    rhi::ManagedPipeline           pipeline_;
    std::array<std::uint32_t, k_slot_count> slots_{};
    rhi::Sampler                   shadow_cmp_sampler_; // hardware PCF taps
    rhi::Sampler                   point_sampler_;      // PCSS blocker search

    rhi::GpuBuffer constants_; // LightingConstants, rewritten each call

    EmptyLightClusters empty_lights_; // bound when no clustered lights are supplied

    IblMaps fallback_ibl_; // bound when no real IBL maps are supplied

    // Bound when no cascaded shadows are supplied (never sampled then).
    rhi::GpuImage  fallback_shadow_;
    rhi::ImageView fallback_shadow_view_;
    // Bound when the frame has no translucent shadow casters (never read).
    rhi::GpuImage  fallback_transmittance_;
    rhi::ImageView fallback_transmittance_view_;
    rhi::GpuBuffer fallback_cascades_;
    // Bound when the frame has no radiance cache (zeroed; never read).
    rhi::GpuBuffer fallback_gi_;

    rhi::DescriptorBuffer frame_descriptor_;   // rebuilt each add_to_graph call
};

} // namespace engine::renderer
