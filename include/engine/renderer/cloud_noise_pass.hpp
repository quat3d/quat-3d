#pragma once

// CloudNoisePass — the volumetric clouds' baked noise (ROADMAP R13.4).
//
// Owns the four tileable textures of Schneider's Nubis layout
// (lib/cloud_noise.slang): the 128³ base volume (Perlin-Worley + Worley
// fBm), the 32³ detail volume (Worley fBm), the 128² curl-noise texture and
// the 512² weather-noise texture, all RGBA16 UNORM (8 bits printed streaks:
// cloud_noise.hpp Texel, #223), baked once by compute at
// creation (blocking) and immutable afterwards (SHADER_READ_ONLY_OPTIMAL),
// so one instance serves every frame in flight. Sampled with sampler()
// (trilinear, REPEAT, linear mip mode).
//
// The detail volume carries a full mip chain (cloud_noise::k_detail_mips,
// each level the 2x2x2 box mean of the one above: cloud_noise_mip.slang).
// Its features (tile / 32, a few tens of metres) are far smaller than a
// distant sample's footprint, so the march reads the level that footprint
// covers (lib/clouds.slang cloud_detail_lod): point-sampling level 0 there
// aliases, and the temporal accumulation then averages the erosion away
// instead of filtering it. The base texels (tile / 128 of a ~25 km tile)
// are never minified at cloud distances, so the base has no chain.
//
// The CPU mirror (cloud_noise.hpp) is the reference the bake is tested
// against.

#include <expected>
#include <string>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

inline constexpr VkFormat cloud_noise_format = VK_FORMAT_R16G16B16A16_UNORM;

class CloudNoisePass {
public:
    [[nodiscard]] static std::expected<CloudNoisePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir);

    CloudNoisePass() = default;
    CloudNoisePass(CloudNoisePass&&) noexcept = default;
    CloudNoisePass& operator=(CloudNoisePass&&) noexcept = default;
    CloudNoisePass(const CloudNoisePass&) = delete;
    CloudNoisePass& operator=(const CloudNoisePass&) = delete;

    [[nodiscard]] bool valid() const { return base_view_.handle() != VK_NULL_HANDLE; }

    [[nodiscard]] VkImageView base_view() const { return base_view_.handle(); }
    [[nodiscard]] VkImageView detail_view() const { return detail_view_.handle(); }
    [[nodiscard]] VkImageView curl_view() const { return curl_view_.handle(); }
    [[nodiscard]] VkImageView weather_view() const { return weather_view_.handle(); }
    [[nodiscard]] VkSampler   sampler() const { return sampler_.handle(); }
    // Raw images, for readback in tests (SHADER_READ_ONLY_OPTIMAL).
    [[nodiscard]] VkImage base_image() const { return base_.handle(); }
    [[nodiscard]] VkImage detail_image() const { return detail_.handle(); }
    [[nodiscard]] VkImage curl_image() const { return curl_.handle(); }
    [[nodiscard]] VkImage weather_image() const { return weather_.handle(); }

private:
    rhi::GpuImage  base_;
    rhi::ImageView base_view_;
    rhi::GpuImage  detail_;
    rhi::ImageView detail_view_;
    rhi::GpuImage  curl_;
    rhi::ImageView curl_view_;
    rhi::GpuImage  weather_;
    rhi::ImageView weather_view_;
    rhi::Sampler   sampler_;
};

} // namespace engine::renderer
