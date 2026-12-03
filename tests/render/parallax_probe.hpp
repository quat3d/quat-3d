#pragma once

// Runs an entry point of assets/shaders/parallax_probe.slang (R28) over a
// list of float4 items on the GPU and reads its float4 results back: the
// relief march, the self-shadow codec and the relief-depth fade.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/compute_pipeline.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace quat::test::parallax {

// Mirrors PushConstants in parallax_probe.slang.
struct ProbePush {
    VkDeviceAddress rays = 0;
    VkDeviceAddress hits = 0;
    std::uint32_t   count = 0;
    std::uint32_t   pad = 0;
};

// Runs `entry` of parallax_probe.slang over `count` items read from `in`;
// returns `out_per_item` float4 per item.
[[nodiscard]] inline std::expected<std::vector<glm::vec4>, engine::core::Error>
run_probe_entry(quat::test::GpuContext& g, const char* entry, const std::vector<glm::vec4>& in,
                std::size_t count, std::size_t out_per_item) {
    auto shader = g.cache.load(g.shader_dir + "/parallax_probe.spv");
    if (!shader) return std::unexpected(shader.error());
    const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ProbePush)};
    engine::rhi::ComputePipeline::CreateInfo info{};
    info.shader = *shader;
    info.entry = entry;
    info.push_constants = {&range, 1};
    auto pipeline = g.cache.create_compute_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    const auto buffer = [&](VkDeviceSize bytes) {
        return g.allocator.create_buffer(
            bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    };
    const VkDeviceSize in_bytes = in.size() * sizeof(glm::vec4);
    const VkDeviceSize out_bytes = count * out_per_item * sizeof(glm::vec4);
    auto in_buf = buffer(in_bytes);
    auto out_buf = buffer(out_bytes);
    if (!in_buf) return std::unexpected(in_buf.error());
    if (!out_buf) return std::unexpected(out_buf.error());
    std::memcpy(in_buf->mapped(), in.data(), in_bytes);
    if (auto f = in_buf->flush(); !f) return std::unexpected(f.error());

    const ProbePush push{engine::rhi::buffer_device_address(g.device.handle(), *in_buf),
                         engine::rhi::buffer_device_address(g.device.handle(), *out_buf),
                         static_cast<std::uint32_t>(count), 0};
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline->handle());
        vkCmdPushConstants(cmd, pipeline->layout(), VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push),
                           &push);
        vkCmdDispatch(cmd, (push.count + 63) / 64, 1, 1);
        VkMemoryBarrier2 b{};
        b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = out_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    std::vector<glm::vec4> out(count * out_per_item);
    std::memcpy(out.data(), out_buf->mapped(), out_bytes);
    return out;
}

} // namespace quat::test::parallax
