#pragma once

// Private to engine_rhi: the bindings of every live DescriptorSetLayout of a
// device, by handle. Pipelines receive bare VkDescriptorSetLayout handles, so
// pipeline creation looks their bindings up here to check them against the
// shaders (#435). Shared by the Device and each layout it created, so neither
// a moved Device nor a layout that outlives it dangles. Guarded by a mutex:
// layouts and pipelines are created rarely, and not only on the main thread.

#include <mutex>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/rhi/shader_reflection.hpp"

namespace engine::rhi::detail {

class SetLayoutRegistry {
public:
    void add(VkDescriptorSetLayout layout, std::vector<DescriptorBinding> bindings) {
        const std::scoped_lock lock(mutex_);
        layouts_[layout] = std::move(bindings);
    }
    void remove(VkDescriptorSetLayout layout) {
        const std::scoped_lock lock(mutex_);
        layouts_.erase(layout);
    }
    // A copy: the entry can be removed by another thread once the lock drops.
    [[nodiscard]] std::optional<std::vector<DescriptorBinding>>
    find(VkDescriptorSetLayout layout) const {
        const std::scoped_lock lock(mutex_);
        const auto it = layouts_.find(layout);
        if (it == layouts_.end()) return std::nullopt;
        return it->second;
    }

private:
    mutable std::mutex mutex_;
    std::unordered_map<VkDescriptorSetLayout, std::vector<DescriptorBinding>> layouts_;
};

} // namespace engine::rhi::detail
