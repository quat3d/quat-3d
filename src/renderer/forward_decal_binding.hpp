#pragma once

// The clustered decals (R24.2) a forward pass applies: set `set` of its
// pipeline layout, lib/forward_decal_set.slang's `g_fdecal` block, with the
// set and every slot taken from the shader's reflection (forward_decal_layout).
// It owns one descriptor buffer, created once and rewritten in place each
// frame: a pass that binds it is owned by one frame-in-flight slot
// (DeferredFrame), so the rewrite happens after that slot's fence and no
// frame still in flight reads it. Renderer-internal.
//
// Created behind a shared_ptr and never moved: the descriptor buffer keeps
// pointers to the function table and the layout held here.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/decal_pass.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/shader_reflection.hpp"

namespace engine::rhi {
class Device;
}

namespace engine::renderer::detail {

class ForwardDecalBinding {
    struct Token {}; // only create() constructs one
public:
    // Fails when the shader declares no g_fdecal block or puts it in a set
    // other than `set` (forward_decal_layout).
    [[nodiscard]] static std::expected<std::shared_ptr<ForwardDecalBinding>, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator,
           const rhi::ShaderReflection& reflection, VkShaderStageFlags stages, std::uint32_t set);

    explicit ForwardDecalBinding(Token /*unused*/) {}
    ForwardDecalBinding(const ForwardDecalBinding&) = delete;
    ForwardDecalBinding& operator=(const ForwardDecalBinding&) = delete;
    ForwardDecalBinding(ForwardDecalBinding&&) = delete;
    ForwardDecalBinding& operator=(ForwardDecalBinding&&) = delete;
    ~ForwardDecalBinding() = default;

    [[nodiscard]] VkDescriptorSetLayout layout() const { return layout_.handle(); }
    [[nodiscard]] const rhi::DescriptorBuffer& descriptor() const { return descriptor_; }

    // Rewrites the set in place with `decals`, or, when they are empty,
    // with stand-ins the shader never reads (it is given decal_count 0):
    // `fallback` for every buffer, `fallback_view` / `fallback_sampler` for
    // the texture table and the sampler.
    void write(const ClusteredDecals& decals, VkDeviceAddress fallback, VkDeviceSize fallback_size,
               VkImageView fallback_view, VkSampler fallback_sampler);

private:
    rhi::DescriptorBufferFunctions               fns_{};
    rhi::DescriptorSetLayout                     layout_;
    std::array<std::uint32_t, fdecal_slot_count> slots_{}; // g_fdecal's reflected slots
    rhi::DescriptorBuffer                        descriptor_;
};

} // namespace engine::renderer::detail
