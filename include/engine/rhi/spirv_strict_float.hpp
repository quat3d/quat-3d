#pragma once

// Strict float SPIR-V (ROADMAP G19.1): decorates every float arithmetic
// result of a module with NoContraction, so the driver may not fuse a
// multiply into a following add. Vulkan then rounds every OpFAdd / OpFSub /
// OpFMul correctly, which lets a compute shader reproduce a CPU reference
// compiled without contraction bit for bit (terrain_edit.slang against
// engine/terrain/edits.hpp).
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

// `spirv` with an OpDecorate NoContraction added (after the module's
// existing annotations) for every float arithmetic result not already
// decorated: OpFAdd, OpFSub, OpFMul, OpFDiv, OpFRem, OpFMod,
// OpVectorTimesScalar, OpMatrixTimes*, OpVectorTimesMatrix, OpOuterProduct,
// OpDot. Fails on a malformed module or one without an annotation section.
[[nodiscard]] std::expected<std::vector<std::uint32_t>, core::Error>
spirv_forbid_contraction(std::span<const std::uint32_t> spirv);

// How many results of `spirv` carry NoContraction / are float arithmetic
// (tests and diagnostics).
struct SpirvContractionCounts {
    std::uint32_t arithmetic = 0;
    std::uint32_t no_contraction = 0;
};
[[nodiscard]] SpirvContractionCounts spirv_contraction_counts(std::span<const std::uint32_t> spirv);

} // namespace engine::rhi
