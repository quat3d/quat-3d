#include "ibl_kernels.hpp"

#include <array>
#include <utility>

#include "engine/rhi/shader_reflection.hpp"

namespace engine::renderer::detail {

namespace {

constexpr std::array<rhi::BindingRequest, ibl_env_count> k_env{{
    {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_skyview", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_transmittance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_samp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_layer", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_base", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_detail", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_curl", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_weather", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_noise_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
}};
constexpr std::array<rhi::BindingRequest, ibl_conv_count> k_conv{{
    {"g_env", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_samp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};
constexpr std::array<rhi::BindingRequest, ibl_lut_count> k_lut{{
    {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};

} // namespace

std::expected<IblKernels, core::Error>
IblKernels::create(const rhi::Device& device, const rhi::DescriptorBufferFunctions& fns,
                   rhi::PipelineCache& cache, const std::string& cooked_shader_dir,
                   std::uint32_t env_push, std::uint32_t irradiance_push,
                   std::uint32_t prefilter_push, std::uint32_t lut_push) {
    IblKernels out;
    auto env = build_compute_kernel(device, fns, cache, cooked_shader_dir, "ibl_bake_env", k_env,
                                    env_push, "ibl");
    if (!env) return std::unexpected(env.error());
    out.env = std::move(*env);
    auto irr = build_compute_kernel(device, fns, cache, cooked_shader_dir, "ibl_irradiance",
                                    k_conv, irradiance_push, "ibl");
    if (!irr) return std::unexpected(irr.error());
    out.irradiance = std::move(*irr);
    auto pre = build_compute_kernel(device, fns, cache, cooked_shader_dir, "ibl_prefilter", k_conv,
                                    prefilter_push, "ibl");
    if (!pre) return std::unexpected(pre.error());
    out.prefilter = std::move(*pre);
    auto lut = build_compute_kernel(device, fns, cache, cooked_shader_dir, "ibl_brdf_lut", k_lut,
                                    lut_push, "ibl");
    if (!lut) return std::unexpected(lut.error());
    out.lut = std::move(*lut);
    return out;
}

} // namespace engine::renderer::detail
