#pragma once

// Private to engine_rhi: the pipeline-creation check that a pipeline's set
// layouts cover what its shaders use (#435). GraphicsPipeline::create,
// ComputePipeline::create and PipelineCache::reload run it.

#include <expected>
#include <span>
#include <string_view>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"

namespace engine::rhi {

class Device;
struct LoadedShader;

// Checks `set_layouts` (each created by DescriptorSetLayout::create on
// `device`) against the descriptors the `stage` entry point `entry` of
// `shader` uses: see check_set_layouts. The error names the shader file.
[[nodiscard]] std::expected<void, core::Error>
check_pipeline_layout(const Device& device, std::span<const VkDescriptorSetLayout> set_layouts,
                      const LoadedShader& shader, std::string_view entry,
                      VkShaderStageFlagBits stage);

} // namespace engine::rhi
