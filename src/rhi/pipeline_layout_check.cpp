#include "pipeline_layout_check.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/shader_reflection.hpp"
#include "set_layout_registry.hpp"

namespace engine::rhi {

std::expected<void, core::Error>
check_pipeline_layout(const Device& device, std::span<const VkDescriptorSetLayout> set_layouts,
                      const LoadedShader& shader, std::string_view entry,
                      VkShaderStageFlagBits stage) {
    const std::string label = shader.path.empty() ? std::string("<uncached shader>") : shader.path;
    const auto found = std::find_if(
        shader.entry_resources.begin(), shader.entry_resources.end(),
        [&](const EntryPointResources& e) { return e.name == entry && e.stage == stage; });
    if (found == shader.entry_resources.end()) {
        return std::unexpected(core::Error{label + " has no entry point '" + std::string(entry) +
                                           "' for this pipeline stage"});
    }
    const auto& registry = device.set_layout_registry();
    if (!registry) {
        return std::unexpected(core::Error{"pipeline layout check: the device has no set-layout "
                                           "registry (moved-from device?)"});
    }
    std::vector<std::vector<DescriptorBinding>> owned;
    owned.reserve(set_layouts.size());
    for (std::size_t i = 0; i < set_layouts.size(); ++i) {
        std::optional<std::vector<DescriptorBinding>> bindings = registry->find(set_layouts[i]);
        if (!bindings) {
            return std::unexpected(core::Error{
                label + ": set layout " + std::to_string(i) +
                " was not created by DescriptorSetLayout::create on this device"});
        }
        owned.push_back(std::move(*bindings));
    }
    const std::vector<std::span<const DescriptorBinding>> views(owned.begin(), owned.end());
    if (auto ok = check_set_layouts(views, *found); !ok) {
        return std::unexpected(core::Error{label + ": pipeline layout does not match the shader: " +
                                           ok.error().message});
    }
    return {};
}

} // namespace engine::rhi
