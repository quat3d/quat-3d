#pragma once

// AerialPerspectivePass — Hillaire 2020's camera-frustum aerial perspective
// volume (ROADMAP R13.3; lib/aerial_perspective.slang, atmos_aerial.slang).
//
// Each frame one small compute pass integrates the atmosphere's
// in-scattering and transmittance along the view rays of a 32x32 screen
// grid into 32 depth slices (quadratically spaced to 96 km), for the sun
// and the moon. The atmospherics composite applies it to opaque pixels at
// their distance (distant terrain takes the haze of the air in front of
// it), and the cloud march to its clouds. One instance per frame in flight:
// the volume is rewritten every frame and read only within it.
//
// R27.4: the march starts at the camera's altitude over the curved planet,
// takes the `atmosphere` settings' medium and carries the exponential
// height fog from `fog_start_m` on (the froxel fog holds it nearer), so
// distant terrain recedes into the same haze the sky shows.

#include <array>
#include <memory>
#include <expected>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/atmosphere_settings.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

inline constexpr std::uint32_t aerial_perspective_size = 32;   // AP_SIZE
inline constexpr std::uint32_t aerial_perspective_slices = 32; // AP_SLICES
inline constexpr float         aerial_perspective_max_km = 96.0F;

struct AerialPerspectiveInputs {
    glm::mat4   inv_view_proj{1.0F}; // clip -> world, without the render jitter
    glm::vec3   sun_to{0.0F, 1.0F, 0.0F};
    float       sun_irradiance = 1.0F; // relative to the reference sun
    glm::vec3   moon_to{0.0F, -1.0F, 0.0F};
    float       moon_irradiance = 0.0F;
    // Sky-view LUT units -> the stored units: the HDR scale times the
    // frame's pre-exposure, so night values keep fp16 precision (a moonlit
    // sky is ~1e-6 of the reference sun, below fp16's normal range).
    float       output_scale = 1.0F;
    VkImageView transmittance = VK_NULL_HANDLE; // AtmospherePass LUTs
    VkImageView multiscatter = VK_NULL_HANDLE;
    // R27.4: the medium the LUTs were baked with, the camera in it, and the
    // height fog (FogMedia's terms; extinction 0 = none).
    AtmosphereMediumGpu medium = make_atmosphere_medium(AtmosphereSettings{});
    float       camera_radius_km = atmosphere_camera_radius_km(AtmosphereSettings{}, 0.0F);
    float       camera_y_m = 0.0F;
    float       fog_extinction = 0.0F; // /m at and below the base
    float       fog_height_falloff = 0.02F;
    float       fog_base_height_m = 0.0F;
    float       fog_anisotropy = 0.6F;
    glm::vec3   fog_albedo{0.9F};
    float       fog_start_m = 0.0F; // the fog begins at this distance along each ray
    // The fog's light, as FogPass lights it (scene units): the directional
    // light's radiance (through the transmittance at each sample), the flat
    // ambient and the IBL diffuse cube x intensity (none: no cube).
    glm::vec3   fog_sun_radiance{0.0F};
    glm::vec3   fog_ambient{0.0F};
    VkImageView irradiance = VK_NULL_HANDLE;
    float       ibl_intensity = 0.0F;
    float       sky_scale = 8.0F; // HDR units per sky-view LUT unit (before pre-exposure)
};

// atmos_aerial.slang ApFrame (std140, 224 bytes).
struct ApFrameGpu {
    glm::mat4           inv_view_proj{1.0F};
    glm::vec4           sun{0.0F};
    glm::vec4           moon{0.0F};
    glm::vec4           view{0.0F};
    glm::vec4           height_fog{0.0F};
    glm::vec4           fog_albedo{0.0F};
    glm::vec4           fog_sun{0.0F};
    glm::vec4           fog_ambient{0.0F};
    AtmosphereMediumGpu medium{};
};
static_assert(sizeof(ApFrameGpu) == 224, "must match atmos_aerial.slang ApFrame");

[[nodiscard]] ApFrameGpu make_ap_frame(const AerialPerspectiveInputs& in);

class AerialPerspectivePass {
public:
    [[nodiscard]] static std::expected<AerialPerspectivePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    AerialPerspectivePass() = default;
    AerialPerspectivePass(AerialPerspectivePass&&) noexcept = default;
    AerialPerspectivePass& operator=(AerialPerspectivePass&&) noexcept = default;
    AerialPerspectivePass(const AerialPerspectivePass&) = delete;
    AerialPerspectivePass& operator=(const AerialPerspectivePass&) = delete;

    [[nodiscard]] bool valid() const { return pipeline_.handle() != VK_NULL_HANDLE; }

    // Declares the volume (RGBA16F, size² x slices; rgb in-scattered
    // luminance in pre-exposed HDR units, i.e. per unit sun irradiance times
    // output_scale; a transmittance) and the pass that fills it.
    [[nodiscard]] std::expected<rhi::ResourceHandle, core::Error>
    add_to_graph(rhi::RenderGraph& graph, const AerialPerspectiveInputs& in);

    [[nodiscard]] VkImage volume_image() const { return volume_.handle(); }

private:
    const rhi::Device* device_ = nullptr;    // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning

    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout       layout_;
    rhi::ManagedPipeline           pipeline_;
    std::array<std::uint32_t, 6>   slots_{};
    std::unique_ptr<IblMaps>       fallback_ibl_; // a cube to bind without IBL
    rhi::DescriptorBuffer          frame_descriptor_;
    rhi::GpuBuffer                 constants_; // ApFrameGpu, host-visible
    rhi::GpuImage                  volume_;
    rhi::ImageView                 volume_view_;
    rhi::Sampler                   sampler_;
};

} // namespace engine::renderer
