#pragma once

// The four compute kernels of the IBL environment bake (ROADMAP R21 / R13.4;
// #212): the sky (and clouds) into an environment cube, its diffuse
// irradiance, its GGX prefiltered mips and the split-sum BRDF LUT. Both
// bakers, the startup IblBaker (ibl_pass.cpp) and the amortised DynamicIbl
// (dynamic_ibl.cpp), build them here, with every descriptor-set layout from
// the shaders' reflection by resource name: no hard-coded set or binding
// index (CLAUDE.md "Slang shader conventions"). The slot enums index each
// kernel's `slots`, the reflected binding of each request. Renderer-internal.

#include <cstdint>
#include <expected>
#include <string>

#include "compute_kernel.hpp"
#include "engine/core/error.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
struct DescriptorBufferFunctions;
} // namespace engine::rhi

namespace engine::renderer::detail {

// ibl_bake_env.slang.
enum IblEnvSlot : std::uint8_t {
    ibl_env_out, ibl_env_skyview, ibl_env_transmittance, ibl_env_sampler, ibl_env_layer,
    ibl_env_base, ibl_env_detail, ibl_env_curl, ibl_env_weather, ibl_env_noise_sampler,
    ibl_env_count
};
// ibl_irradiance.slang and ibl_prefilter.slang (the same three resources).
enum IblConvSlot : std::uint8_t { ibl_conv_env, ibl_conv_sampler, ibl_conv_out, ibl_conv_count };
// ibl_brdf_lut.slang.
enum IblLutSlot : std::uint8_t { ibl_lut_out, ibl_lut_count };

struct IblKernels {
    ComputeKernel env;
    ComputeKernel irradiance;
    ComputeKernel prefilter;
    ComputeKernel lut;

    // `env_push` .. `lut_push`: each shader's push-constant block size.
    [[nodiscard]] static std::expected<IblKernels, core::Error>
    create(const rhi::Device& device, const rhi::DescriptorBufferFunctions& fns,
           rhi::PipelineCache& cache, const std::string& cooked_shader_dir,
           std::uint32_t env_push, std::uint32_t irradiance_push, std::uint32_t prefilter_push,
           std::uint32_t lut_push);

    // The reflected binding of `slot` in each kernel.
    [[nodiscard]] std::uint32_t env_slot(IblEnvSlot slot) const { return env.slots[slot]; }
    [[nodiscard]] std::uint32_t irradiance_slot(IblConvSlot slot) const {
        return irradiance.slots[slot];
    }
    [[nodiscard]] std::uint32_t prefilter_slot(IblConvSlot slot) const {
        return prefilter.slots[slot];
    }
    [[nodiscard]] std::uint32_t lut_slot(IblLutSlot slot) const { return lut.slots[slot]; }
};

} // namespace engine::renderer::detail
