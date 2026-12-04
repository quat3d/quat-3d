#include "forward_decal_binding.hpp"

#include <string>
#include <utility>

#include "engine/rhi/device.hpp"

namespace engine::renderer::detail {

std::expected<std::shared_ptr<ForwardDecalBinding>, core::Error>
ForwardDecalBinding::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                            const rhi::ShaderReflection& reflection, VkShaderStageFlags stages,
                            std::uint32_t set) {
    auto layout = forward_decal_layout(reflection, stages, set);
    if (!layout) return std::unexpected(layout.error());

    auto out = std::make_shared<ForwardDecalBinding>(Token{});
    out->fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out->fns_.valid()) {
        return std::unexpected(
            core::Error{"forward decals: descriptor buffer functions unavailable"});
    }
    out->slots_ = layout->slots;
    auto set_layout = rhi::DescriptorSetLayout::create(device, out->fns_, layout->bindings);
    if (!set_layout) return std::unexpected(set_layout.error());
    out->layout_ = std::move(*set_layout);
    // One buffer for the pass's lifetime (see the header): `out` is on the
    // heap and never moves, so the buffer's pointers to fns_ and layout_ hold.
    auto descriptor = rhi::DescriptorBuffer::create(device, allocator, out->fns_, out->layout_);
    if (!descriptor) return std::unexpected(descriptor.error());
    out->descriptor_ = std::move(*descriptor);
    return out;
}

void ForwardDecalBinding::write(const ClusteredDecals& decals, VkDeviceAddress fallback,
                                VkDeviceSize fallback_size, VkImageView fallback_view,
                                VkSampler fallback_sampler) {
    write_forward_decal_descriptors(descriptor_, slots_, decals, fallback, fallback_size,
                                    fallback_view, fallback_sampler);
}

} // namespace engine::renderer::detail
