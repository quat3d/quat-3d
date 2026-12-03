// DecalPass's clustered decals for forward passes (ROADMAP R24.2) — see
// include/engine/renderer/decal_pass.hpp and decal_clusters.hpp.

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "compute_kernel.hpp"
#include "decal_frame.hpp"
#include "engine/renderer/decal_clusters.hpp"
#include "engine/renderer/decal_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/shader_reflection.hpp"

namespace engine::renderer {

namespace {

enum ClusterSlot : std::uint8_t {
    k_params, k_frame, k_decals, k_bounds, k_grid, k_indices, k_counter, k_slot_count
};
constexpr std::array<rhi::BindingRequest, k_slot_count> k_cluster_bindings{{
    {"g_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_decals", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_bounds", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_grid", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_indices", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_counter", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

constexpr std::uint32_t k_cluster_group = 64; // decal_cluster_cull.slang numthreads
constexpr VkDeviceSize  k_frame_bytes = sizeof(detail::DecalFrameConstants);
constexpr VkDeviceSize  k_decals_bytes = sizeof(DecalGpu) * decal_max_count;
constexpr VkDeviceSize  k_bounds_bytes = sizeof(DecalBoundsGpu) * decal_max_count;
constexpr VkDeviceSize  k_grid_bytes = VkDeviceSize{cluster_count} * 2 * sizeof(std::uint32_t);
constexpr VkDeviceSize  k_indices_bytes =
    VkDeviceSize{max_cluster_decal_indices} * sizeof(std::uint32_t);
constexpr VkDeviceSize  k_counter_bytes = sizeof(std::uint32_t);

} // namespace

std::array<rhi::DescriptorBinding, 6> forward_decal_bindings(std::uint32_t set,
                                                             VkShaderStageFlags stages) {
    return {{
        {set, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages},
        {set, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages},
        {set, 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages},
        {set, 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages},
        {set, 4, VK_DESCRIPTOR_TYPE_SAMPLER, 1, stages},
        {set, 5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, decal_max_textures, stages},
    }};
}

std::expected<void, core::Error>
check_forward_decal_reflection(const rhi::ShaderReflection& reflection, std::uint32_t set) {
    // lib/forward_decal_set.slang's names, in forward_decal_bindings' order.
    constexpr std::array<std::string_view, 6> k_names{
        "g_fdecals", "g_fdecal_bounds", "g_fdecal_grid", "g_fdecal_indices", "g_fdecal_sampler",
        "g_fdecal_textures"};
    const auto expected = forward_decal_bindings(set, 0);
    for (std::size_t i = 0; i < k_names.size(); ++i) {
        const rhi::DescriptorBinding* b = reflection.find_binding(k_names[i]);
        const rhi::DescriptorBinding& want = expected[i];
        if (b == nullptr || b->set != want.set || b->binding != want.binding ||
            b->type != want.type || b->count != want.count) {
            return std::unexpected(core::Error{"forward decals: shader parameter " +
                                               std::string(k_names[i]) +
                                               " is missing or not where the layout puts it"});
        }
    }
    return {};
}

void write_forward_decal_descriptors(rhi::DescriptorBuffer& descriptor,
                                     const ClusteredDecals& decals, VkDeviceAddress fallback,
                                     VkDeviceSize fallback_size, VkImageView fallback_view,
                                     VkSampler fallback_sampler) {
    const bool live = decals.valid();
    const auto buffer = [&](std::uint32_t binding, VkDeviceAddress address, VkDeviceSize size) {
        if (live) {
            descriptor.write_storage_buffer(binding, address, size);
        } else {
            descriptor.write_storage_buffer(binding, fallback, fallback_size);
        }
    };
    buffer(0, decals.decals, decals.decals_size);
    buffer(1, decals.bounds, decals.bounds_size);
    buffer(2, decals.grid, decals.grid_size);
    buffer(3, decals.indices, decals.indices_size);
    descriptor.write_sampler(4, live && decals.sampler != VK_NULL_HANDLE ? decals.sampler
                                                                          : fallback_sampler);
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    for (std::uint32_t i = 0; i < decal_max_textures; ++i) {
        const bool own = live && i < decals.textures.size() && decals.textures[i] != VK_NULL_HANDLE;
        const VkImageView v = own ? decals.textures[i] : fallback_view;
        descriptor.write_sampled_image(5, v, ro, i);
    }
}

void read_clustered_decals(rhi::RenderGraph::PassBuilder& pass, const ClusteredDecals& decals) {
    if (!decals.valid()) return;
    pass.reads(decals.bounds_handle, rhi::ResourceUsage::buffer_read_fragment)
        .reads(decals.grid_handle, rhi::ResourceUsage::buffer_read_fragment)
        .reads(decals.indices_handle, rhi::ResourceUsage::buffer_read_fragment);
}

std::expected<void, core::Error> DecalPass::create_clusters(rhi::PipelineCache& cache,
                                                            const std::string& dir) {
    auto kernel = detail::build_compute_kernel(*device_, *fns_, cache, dir, "decal_cluster_cull",
                                               k_cluster_bindings, 0, "decal cluster cull");
    if (!kernel) return std::unexpected(kernel.error());
    cluster_ = std::make_unique<detail::ComputeKernel>(std::move(*kernel));
    // GPU-written; TRANSFER_SRC lets tests and tools read them back.
    const auto device_buffer = [&](VkDeviceSize size, VkBufferUsageFlags extra) {
        return allocator_->create_buffer(size,
                                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                             VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT | extra,
                                         VMA_MEMORY_USAGE_AUTO);
    };
    auto grid = device_buffer(k_grid_bytes, 0);
    if (!grid) return std::unexpected(grid.error());
    grid_ = std::move(*grid);
    auto indices = device_buffer(k_indices_bytes, 0);
    if (!indices) return std::unexpected(indices.error());
    indices_ = std::move(*indices);
    auto counter = device_buffer(k_counter_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (!counter) return std::unexpected(counter.error());
    counter_ = std::move(*counter);
    auto set = detail::make_descriptor(*device_, *allocator_, *fns_, *cluster_);
    if (!set) return std::unexpected(set.error());
    cluster_set_ = std::move(*set);

    const VkDevice vk = device_->handle();
    const auto& s = cluster_->slots;
    cluster_set_.write_uniform_buffer(s[k_frame], rhi::buffer_device_address(vk, constants_),
                                      k_frame_bytes);
    cluster_set_.write_storage_buffer(s[k_decals], rhi::buffer_device_address(vk, decals_),
                                      k_decals_bytes);
    cluster_set_.write_storage_buffer(s[k_bounds], rhi::buffer_device_address(vk, bounds_),
                                      k_bounds_bytes);
    cluster_set_.write_storage_buffer(s[k_grid], rhi::buffer_device_address(vk, grid_),
                                      k_grid_bytes);
    cluster_set_.write_storage_buffer(s[k_indices], rhi::buffer_device_address(vk, indices_),
                                      k_indices_bytes);
    cluster_set_.write_storage_buffer(s[k_counter], rhi::buffer_device_address(vk, counter_),
                                      k_counter_bytes);
    return {};
}

std::expected<ClusteredDecals, core::Error>
DecalPass::add_cluster_cull(rhi::RenderGraph& graph, const ClusteredLights& lights) {
    if (frame_count_ == 0 || frame_graph_ != &graph || !lights.valid() || !cluster_) {
        return ClusteredDecals{};
    }
    // The light cull's ClusterParams (it may live in another frame slot's
    // pass, so its address is written every frame).
    cluster_set_.write_uniform_buffer(cluster_->slots[k_params], lights.buffers.params,
                                      lights.buffers.params_size);

    const VkDevice vk = device_->handle();
    ClusteredDecals out;
    out.decals = rhi::buffer_device_address(vk, decals_);
    out.bounds = rhi::buffer_device_address(vk, bounds_);
    out.grid = rhi::buffer_device_address(vk, grid_);
    out.indices = rhi::buffer_device_address(vk, indices_);
    out.decals_size = k_decals_bytes;
    out.bounds_size = k_bounds_bytes;
    out.grid_size = k_grid_bytes;
    out.indices_size = k_indices_bytes;
    out.sampler = sampler_.handle();
    out.textures = views_;
    out.bounds_handle = frame_bounds_;
    out.grid_handle = graph.import_buffer("decal_cluster_grid", grid_.handle(), k_grid_bytes);
    out.indices_handle =
        graph.import_buffer("decal_cluster_indices", indices_.handle(), k_indices_bytes);
    out.count = frame_count_;
    const rhi::ResourceHandle counter =
        graph.import_buffer("decal_cluster_counter", counter_.handle(), k_counter_bytes);

    (void)graph.add_pass("decal_cluster_reset", rhi::PassType::transfer)
        .writes(counter, rhi::ResourceUsage::transfer_dst)
        .execute([counter](rhi::PassContext& ctx) {
            vkCmdFillBuffer(ctx.cmd(), ctx.resolve(counter).buffer, 0, k_counter_bytes, 0);
        });
    (void)graph.add_pass("decal_cluster_cull", rhi::PassType::compute)
        .reads(lights.params, rhi::ResourceUsage::buffer_read_compute)
        .reads(out.bounds_handle, rhi::ResourceUsage::buffer_read_compute)
        .writes(counter, rhi::ResourceUsage::buffer_write_compute)
        .writes(out.grid_handle, rhi::ResourceUsage::buffer_write_compute)
        .writes(out.indices_handle, rhi::ResourceUsage::buffer_write_compute)
        .execute([this](rhi::PassContext& ctx) {
            cluster_->dispatch(ctx.cmd(), cluster_set_, nullptr,
                               detail::groups_of(cluster_count, k_cluster_group), 1, 1);
        });
    return out;
}

} // namespace engine::renderer
