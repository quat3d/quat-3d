// DecalPass's clustered decals for forward passes (ROADMAP R24.2) — see
// include/engine/renderer/decal_pass.hpp and decal_clusters.hpp.

#include <array>
#include <cstdint>
#include <string>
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

// decal_cluster_cull.slang: the box tests, one bit per decal per cluster.
enum CullSlot : std::uint8_t { k_params, k_frame, k_decals, k_bounds, k_masks, k_cull_slot_count };
constexpr std::array<rhi::BindingRequest, k_cull_slot_count> k_cull_bindings{{
    {"g_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_decals", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_bounds", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_masks", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

// decal_cluster_offsets.slang: every cluster's list offset, one workgroup.
enum OffsetsSlot : std::uint8_t { k_offsets_params, k_offsets_masks, k_offsets_slot_count };
constexpr std::array<rhi::BindingRequest, k_offsets_slot_count> k_offsets_bindings{{
    {"g_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_masks", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

// decal_cluster_pack.slang: the masks packed into the grid + index list.
enum PackSlot : std::uint8_t {
    k_pack_params, k_pack_frame, k_pack_masks, k_pack_grid, k_pack_indices, k_pack_slot_count
};
constexpr std::array<rhi::BindingRequest, k_pack_slot_count> k_pack_bindings{{
    {"g_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_masks", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_grid", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_indices", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

constexpr std::uint32_t k_cluster_group = 64; // numthreads of both cluster kernels
constexpr VkDeviceSize  k_frame_bytes = sizeof(detail::DecalFrameConstants);
constexpr VkDeviceSize  k_decals_bytes = sizeof(DecalGpu) * decal_max_count;
constexpr VkDeviceSize  k_bounds_bytes = sizeof(DecalBoundsGpu) * decal_max_count;
constexpr VkDeviceSize  k_grid_bytes = VkDeviceSize{cluster_count} * 2 * sizeof(std::uint32_t);
constexpr VkDeviceSize  k_indices_bytes =
    VkDeviceSize{max_cluster_decal_indices} * sizeof(std::uint32_t);
// Every cluster's mask words, then every cluster's untruncated hit count and
// its list offset (lib/decal_cluster.slang).
constexpr VkDeviceSize k_masks_bytes =
    VkDeviceSize{cluster_count} * (decal_cluster_mask_words + 2) * sizeof(std::uint32_t);

} // namespace

std::expected<ForwardDecalLayout, core::Error>
forward_decal_layout(const rhi::ShaderReflection& reflection, VkShaderStageFlags stages,
                     std::uint32_t expected_set) {
    // lib/forward_decal_set.slang's members, in ForwardDecalSlot order.
    constexpr std::array<rhi::BindingRequest, fdecal_slot_count> k_requests{{
        {"g_fdecal.decals", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_fdecal.bounds", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_fdecal.grid", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_fdecal.indices", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_fdecal.sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
        {"g_fdecal.textures", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    }};
    const rhi::DescriptorBinding* first = reflection.find_binding(k_requests[0].name);
    if (first == nullptr) {
        return std::unexpected(
            core::Error{"forward decals: the shader declares no g_fdecal block "
                        "(import forward_decal_set)"});
    }
    if (first->set != expected_set) {
        return std::unexpected(core::Error{"forward decals: g_fdecal is in set " +
                                           std::to_string(first->set) + ", the pass binds it as " +
                                           std::to_string(expected_set)});
    }
    auto bindings = rhi::reflected_bindings(reflection, k_requests, stages, first->set);
    if (!bindings) {
        return std::unexpected(core::Error{"forward decals: " + bindings.error().message});
    }
    if ((*bindings)[fdecal_textures].count != decal_max_textures) {
        return std::unexpected(core::Error{
            "forward decals: g_fdecal.textures holds " +
            std::to_string((*bindings)[fdecal_textures].count) + " textures, DecalTextures " +
            std::to_string(decal_max_textures)});
    }
    ForwardDecalLayout out;
    out.set = first->set;
    for (std::size_t i = 0; i < fdecal_slot_count; ++i) out.slots[i] = (*bindings)[i].binding;
    out.bindings = std::move(*bindings);
    return out;
}

void write_forward_decal_descriptors(rhi::DescriptorBuffer& descriptor,
                                     const std::array<std::uint32_t, fdecal_slot_count>& slots,
                                     const ClusteredDecals& decals, VkDeviceAddress fallback,
                                     VkDeviceSize fallback_size, VkImageView fallback_view,
                                     VkSampler fallback_sampler) {
    const bool live = decals.valid();
    const auto buffer = [&](ForwardDecalSlot slot, VkDeviceAddress address, VkDeviceSize size) {
        if (live) {
            descriptor.write_storage_buffer(slots[slot], address, size);
        } else {
            descriptor.write_storage_buffer(slots[slot], fallback, fallback_size);
        }
    };
    buffer(fdecal_decals, decals.decals, decals.decals_size);
    buffer(fdecal_bounds, decals.bounds, decals.bounds_size);
    buffer(fdecal_grid, decals.grid, decals.grid_size);
    buffer(fdecal_indices, decals.indices, decals.indices_size);
    descriptor.write_sampler(slots[fdecal_sampler],
                             live && decals.sampler != VK_NULL_HANDLE ? decals.sampler
                                                                      : fallback_sampler);
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    for (std::uint32_t i = 0; i < decal_max_textures; ++i) {
        const bool own = live && i < decals.textures.size() && decals.textures[i] != VK_NULL_HANDLE;
        const VkImageView v = own ? decals.textures[i] : fallback_view;
        descriptor.write_sampled_image(slots[fdecal_textures], v, ro, i);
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
    auto cull = detail::build_compute_kernel(*device_, *fns_, cache, dir, "decal_cluster_cull",
                                             k_cull_bindings, 0, "decal cluster cull");
    if (!cull) return std::unexpected(cull.error());
    cluster_ = std::make_unique<detail::ComputeKernel>(std::move(*cull));
    auto offsets = detail::build_compute_kernel(*device_, *fns_, cache, dir, "decal_cluster_offsets",
                                                k_offsets_bindings, 0, "decal cluster offsets");
    if (!offsets) return std::unexpected(offsets.error());
    offsets_ = std::make_unique<detail::ComputeKernel>(std::move(*offsets));
    auto pack = detail::build_compute_kernel(*device_, *fns_, cache, dir, "decal_cluster_pack",
                                             k_pack_bindings, 0, "decal cluster pack");
    if (!pack) return std::unexpected(pack.error());
    pack_ = std::make_unique<detail::ComputeKernel>(std::move(*pack));
    // GPU-written; TRANSFER_SRC lets tests and tools read them back.
    const auto device_buffer = [&](VkDeviceSize size) {
        return allocator_->create_buffer(size,
                                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                             VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                         VMA_MEMORY_USAGE_AUTO);
    };
    auto grid = device_buffer(k_grid_bytes);
    if (!grid) return std::unexpected(grid.error());
    grid_ = std::move(*grid);
    auto indices = device_buffer(k_indices_bytes);
    if (!indices) return std::unexpected(indices.error());
    indices_ = std::move(*indices);
    auto masks = device_buffer(k_masks_bytes);
    if (!masks) return std::unexpected(masks.error());
    masks_ = std::move(*masks);
    auto cull_set = detail::make_descriptor(*device_, *allocator_, *fns_, *cluster_);
    if (!cull_set) return std::unexpected(cull_set.error());
    cluster_set_ = std::move(*cull_set);
    auto offsets_set = detail::make_descriptor(*device_, *allocator_, *fns_, *offsets_);
    if (!offsets_set) return std::unexpected(offsets_set.error());
    offsets_set_ = std::move(*offsets_set);
    auto pack_set = detail::make_descriptor(*device_, *allocator_, *fns_, *pack_);
    if (!pack_set) return std::unexpected(pack_set.error());
    pack_set_ = std::move(*pack_set);

    const VkDevice vk = device_->handle();
    const auto& s = cluster_->slots;
    cluster_set_.write_uniform_buffer(s[k_frame], rhi::buffer_device_address(vk, constants_),
                                      k_frame_bytes);
    cluster_set_.write_storage_buffer(s[k_decals], rhi::buffer_device_address(vk, decals_),
                                      k_decals_bytes);
    cluster_set_.write_storage_buffer(s[k_bounds], rhi::buffer_device_address(vk, bounds_),
                                      k_bounds_bytes);
    cluster_set_.write_storage_buffer(s[k_masks], rhi::buffer_device_address(vk, masks_),
                                      k_masks_bytes);
    offsets_set_.write_storage_buffer(offsets_->slots[k_offsets_masks],
                                      rhi::buffer_device_address(vk, masks_), k_masks_bytes);
    const auto& q = pack_->slots;
    pack_set_.write_uniform_buffer(q[k_pack_frame], rhi::buffer_device_address(vk, constants_),
                                   k_frame_bytes);
    pack_set_.write_storage_buffer(q[k_pack_masks], rhi::buffer_device_address(vk, masks_),
                                   k_masks_bytes);
    pack_set_.write_storage_buffer(q[k_pack_grid], rhi::buffer_device_address(vk, grid_),
                                   k_grid_bytes);
    pack_set_.write_storage_buffer(q[k_pack_indices], rhi::buffer_device_address(vk, indices_),
                                   k_indices_bytes);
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
    offsets_set_.write_uniform_buffer(offsets_->slots[k_offsets_params], lights.buffers.params,
                                      lights.buffers.params_size);
    pack_set_.write_uniform_buffer(pack_->slots[k_pack_params], lights.buffers.params,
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
    const rhi::ResourceHandle masks =
        graph.import_buffer("decal_cluster_masks", masks_.handle(), k_masks_bytes);

    // Every decal/cluster pair is tested once, into the masks; the offsets
    // pass scans the hit counts in cluster order and the pack lays the lists
    // out at those offsets (decal_cluster_offsets / _pack.slang).
    (void)graph.add_pass("decal_cluster_cull", rhi::PassType::compute)
        .reads(lights.params, rhi::ResourceUsage::buffer_read_compute)
        .reads(out.bounds_handle, rhi::ResourceUsage::buffer_read_compute)
        .writes(masks, rhi::ResourceUsage::buffer_write_compute)
        .execute([this](rhi::PassContext& ctx) {
            cluster_->dispatch(ctx.cmd(), cluster_set_, nullptr,
                               detail::groups_of(cluster_count, k_cluster_group), 1, 1);
        });
    (void)graph.add_pass("decal_cluster_offsets", rhi::PassType::compute)
        .reads(lights.params, rhi::ResourceUsage::buffer_read_compute)
        .writes(masks, rhi::ResourceUsage::buffer_write_compute)
        .execute([this](rhi::PassContext& ctx) {
            offsets_->dispatch(ctx.cmd(), offsets_set_, nullptr, 1, 1, 1);
        });
    (void)graph.add_pass("decal_cluster_pack", rhi::PassType::compute)
        .reads(lights.params, rhi::ResourceUsage::buffer_read_compute)
        .reads(masks, rhi::ResourceUsage::buffer_read_compute)
        .writes(out.grid_handle, rhi::ResourceUsage::buffer_write_compute)
        .writes(out.indices_handle, rhi::ResourceUsage::buffer_write_compute)
        .execute([this](rhi::PassContext& ctx) {
            pack_->dispatch(ctx.cmd(), pack_set_, nullptr,
                            detail::groups_of(cluster_count, k_cluster_group), 1, 1);
        });
    return out;
}

} // namespace engine::renderer
