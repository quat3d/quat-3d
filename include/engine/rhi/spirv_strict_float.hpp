#pragma once

// Strict float SPIR-V (ROADMAP G19.1): decorates every float arithmetic
// result of a module with NoContraction, so the driver may not fuse a
// multiply into a following add. Vulkan then rounds every OpFAdd / OpFSub /
// OpFMul correctly, which lets a compute shader reproduce a CPU reference
// compiled without contraction bit for bit (terrain_edit.slang against
// engine/terrain/edits.hpp).
//
// Strict float also declares the 32-bit float-controls modes the device
// offers (StrictFloatOptions). Without SignedZeroInfNanPreserve, MoltenVK's
// SPIRV-Cross asks Metal for fast math despite NoContraction; with it, for
// MTLMathModeSafe (#425). That does not make MoltenVK exact: CI's macOS
// device was as far off the CPU with the mode as without, so whether Metal
// honours strict float there is unverified (#448). GpuTileSource checks at
// run time and falls back to the CPU.
//
// Slang has `precise`, but slangc 2025.6.1 drops it when emitting SPIR-V
// directly (no NoContraction appears), so shaders that need it are loaded
// through PipelineCache::load(path, {.strict_float = true}), which applies
// this pass before creating the module (and again on hot reload).

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::rhi {

struct StrictFloatOptions {
    // Also declare SignedZeroInfNanPreserve for 32-bit floats on every entry
    // point (float controls; the capability, plus SPV_KHR_float_controls
    // before SPIR-V 1.4). NoContraction alone does not reach MoltenVK:
    // SPIRV-Cross (CompilerMSL::get_fp_fast_math_flags) reads only the
    // execution modes, and without this one MoltenVK compiles the shader
    // with Metal fast math. With it, MoltenVK asks for MTLMathModeSafe.
    // That is necessary but not shown to be sufficient: strict vista tiles
    // stayed 170 m off on CI's macOS device either way (#448). Only where
    // the device offers shaderSignedZeroInfNanPreserveFloat32.
    bool preserve_signed_zero_inf_nan = false;
    // RoundingModeRTE 32 / DenormPreserve 32: pin the rounding (to nearest
    // even, as the CPU) and keep subnormals (as the CPU), which Vulkan
    // otherwise leaves to the implementation. Only where the device offers
    // them for 32-bit floats independently of the other widths.
    bool rounding_rte = false;
    bool denorm_preserve = false;
};

// `spirv` with an OpDecorate NoContraction added (after the module's
// existing annotations) for every float arithmetic result not already
// decorated: OpFAdd, OpFSub, OpFMul, OpFDiv, OpFRem, OpFMod,
// OpVectorTimesScalar, OpMatrixTimes*, OpVectorTimesMatrix, OpOuterProduct,
// OpDot; and the float-controls mode `options` asks for. Idempotent. Fails on
// a malformed module or one without an annotation section.
[[nodiscard]] std::expected<std::vector<std::uint32_t>, core::Error>
spirv_forbid_contraction(std::span<const std::uint32_t> spirv, StrictFloatOptions options = {});

// How many results of `spirv` carry NoContraction / are float arithmetic,
// and how many entry points declare each 32-bit float-controls mode, with
// whether the module declares its capability (tests and diagnostics).
struct SpirvContractionCounts {
    std::uint32_t arithmetic = 0;
    std::uint32_t no_contraction = 0;
    std::uint32_t entry_points = 0;
    std::uint32_t preserving_entry_points = 0; // SignedZeroInfNanPreserve 32
    std::uint32_t rte_entry_points = 0;        // RoundingModeRTE 32
    std::uint32_t denorm_entry_points = 0;     // DenormPreserve 32
    bool          preserve_capability = false;
    bool          rte_capability = false;
    bool          denorm_capability = false;
};
[[nodiscard]] SpirvContractionCounts spirv_contraction_counts(std::span<const std::uint32_t> spirv);

} // namespace engine::rhi
