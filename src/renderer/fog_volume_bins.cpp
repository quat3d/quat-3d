#include "fog_volume_bins.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "engine/renderer/light_cull_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/shader_reflection.hpp"

namespace engine::renderer::detail {

namespace {

// fog_volume_cull.slang's push constants.
struct FogCullPush {
    std::uint32_t volume_count = 0;
    std::uint32_t capacity = 0;
    std::uint32_t pad0 = 0;
    std::uint32_t pad1 = 0;
};

enum CullSlot : std::uint8_t { c_params, c_volumes, c_grid, c_indices, c_counter, c_count };
constexpr std::array<rhi::BindingRequest, c_count> k_cull_bindings{{
    {"g_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_volumes", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_grid", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_indices", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_counter", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

constexpr std::uint32_t k_group_size = 64; // CULL_GROUP_SIZE
constexpr VkDeviceSize  k_counter_bytes = sizeof(std::uint32_t);

[[nodiscard]] std::expected<rhi::GpuBuffer, core::Error>
device_buffer(rhi::GpuAllocator& allocator, VkDeviceSize size, VkBufferUsageFlags usage) {
    return allocator.create_buffer(size,
                                   usage | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                       VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                   VMA_MEMORY_USAGE_AUTO);
}

} // namespace

std::expected<FogVolumeBins, core::Error>
FogVolumeBins::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                      rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    FogVolumeBins out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!fns.valid()) return std::unexpected(core::Error{"fog bins: descriptor buffers unavailable"});
    auto kernel = build_compute_kernel(device, fns, cache, cooked_shader_dir, "fog_volume_cull",
                                       k_cull_bindings, sizeof(FogCullPush), "fog bins");
    if (!kernel) return std::unexpected(kernel.error());
    out.kernel_ = std::move(*kernel);
    auto grid = device_buffer(allocator, grid_bytes(), 0);
    if (!grid) return std::unexpected(grid.error());
    out.grid_ = std::move(*grid);
    auto indices = device_buffer(allocator, indices_bytes(), 0);
    if (!indices) return std::unexpected(indices.error());
    out.indices_ = std::move(*indices);
    auto counter = device_buffer(allocator, k_counter_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (!counter) return std::unexpected(counter.error());
    out.counter_ = std::move(*counter);
    const VkDevice vk = device.handle();
    out.grid_address_ = rhi::buffer_device_address(vk, out.grid_);
    out.indices_address_ = rhi::buffer_device_address(vk, out.indices_);
    out.counter_address_ = rhi::buffer_device_address(vk, out.counter_);
    return out;
}

std::expected<FogVolumeBins::Lists, core::Error>
FogVolumeBins::add_to_graph(rhi::RenderGraph& graph, const ClusteredLights& clusters,
                            VkDeviceAddress volumes, VkDeviceSize volumes_bytes,
                            std::uint32_t count, std::uint32_t capacity) {
    // The function table is loaded here, into this (heap-held) object, so
    // the descriptor buffer that references it outlives no copy of it.
    if (!fns_.valid()) fns_ = rhi::DescriptorBufferFunctions::load(device_->handle());
    auto descriptor = make_descriptor(*device_, *allocator_, fns_, kernel_);
    if (!descriptor) return std::unexpected(descriptor.error());
    descriptor_ = std::move(*descriptor);
    const auto& s = kernel_.slots;
    descriptor_.write_uniform_buffer(s[c_params], clusters.buffers.params,
                                     clusters.buffers.params_size);
    descriptor_.write_storage_buffer(s[c_volumes], volumes, volumes_bytes);
    descriptor_.write_storage_buffer(s[c_grid], grid_address_, grid_bytes());
    descriptor_.write_storage_buffer(s[c_indices], indices_address_, indices_bytes());
    descriptor_.write_storage_buffer(s[c_counter], counter_address_, k_counter_bytes);

    Lists out;
    out.grid = graph.import_buffer("fog_volume_grid", grid_.handle(), grid_bytes());
    out.indices = graph.import_buffer("fog_volume_indices", indices_.handle(), indices_bytes());
    const rhi::ResourceHandle counter =
        graph.import_buffer("fog_volume_counter", counter_.handle(), k_counter_bytes);
    (void)graph.add_pass("fog_volume_cull_reset", rhi::PassType::transfer)
        .writes(counter, rhi::ResourceUsage::transfer_dst)
        .execute([counter](rhi::PassContext& ctx) {
            vkCmdFillBuffer(ctx.cmd(), ctx.resolve(counter).buffer, 0, k_counter_bytes, 0);
        });
    FogCullPush push;
    push.volume_count = count;
    push.capacity = capacity == 0 ? fog_volume_bin_capacity
                                  : std::min(capacity, fog_volume_bin_capacity);
    (void)graph.add_pass("fog_volume_cull", rhi::PassType::compute)
        .reads(clusters.params, rhi::ResourceUsage::buffer_read_compute)
        .writes(counter, rhi::ResourceUsage::buffer_write_compute)
        .writes(out.grid, rhi::ResourceUsage::buffer_write_compute)
        .writes(out.indices, rhi::ResourceUsage::buffer_write_compute)
        .execute([this, push](rhi::PassContext& ctx) {
            kernel_.dispatch(ctx.cmd(), descriptor_, &push,
                             (cluster_count + k_group_size - 1) / k_group_size, 1, 1);
        });
    return out;
}

} // namespace engine::renderer::detail
