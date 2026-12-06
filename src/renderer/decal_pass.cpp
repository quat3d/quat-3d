#include "engine/renderer/decal_pass.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>

#include "compute_kernel.hpp"
#include "decal_frame.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"decal pass: " + std::move(what)});
}


enum CullSlot : std::uint8_t { c_frame, c_decals, c_bounds, c_count };
constexpr std::array<rhi::BindingRequest, c_count> k_cull_bindings{{
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_decals", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_bounds", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

enum ApplySlot : std::uint8_t {
    a_frame, a_decals, a_bounds, a_depth, a_shading, a_albedo, a_normal_in, a_normal, a_material, a_emissive, a_sampler,
    a_textures, a_count
};
constexpr std::array<rhi::BindingRequest, a_count> k_apply_bindings{{
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_decals", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_bounds", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_depth", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_shading", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_albedo", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_normal_in", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_normal", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_material", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_emissive", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_textures", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
}};

constexpr std::uint32_t k_cull_group = 64; // decal_cull.slang numthreads
constexpr VkDeviceSize  k_decals_bytes = sizeof(DecalGpu) * decal_max_count;
constexpr VkDeviceSize  k_bounds_bytes = sizeof(DecalBoundsGpu) * decal_max_count;
// Anisotropic filtering of decal textures (where the device offers it).
constexpr float k_max_anisotropy = 16.0F;

[[nodiscard]] std::expected<rhi::GpuBuffer, core::Error>
host_buffer(rhi::GpuAllocator& allocator, VkDeviceSize size, VkBufferUsageFlags usage) {
    return allocator.create_buffer(
        size, usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

} // namespace

DecalPass::DecalPass() = default;
DecalPass::~DecalPass() = default;
DecalPass::DecalPass(DecalPass&&) noexcept = default;
DecalPass& DecalPass::operator=(DecalPass&&) noexcept = default;

std::expected<DecalPass, core::Error>
DecalPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                  rhi::PipelineCache& cache, const rhi::TransferContext& transfer,
                  const std::string& cooked_shader_dir) {
    if (!device.dynamic_image_indexing()) {
        return fail("the device cannot index arrays of sampled images");
    }
    // The apply pass rewrites GBuffer formats as storage images (RGBA8 is
    // mandatory; RG16F comes with the extended formats the device requires).
    for (const VkFormat format :
         {gbuffer_albedo_format, gbuffer_normal_format, gbuffer_material_format,
          gbuffer_emissive_format}) {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(device.physical_device(), format, &props);
        if ((props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) == 0) {
            return fail("a GBuffer format has no storage-image support");
        }
    }
    DecalPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.fns_ = std::make_unique<rhi::DescriptorBufferFunctions>(
        rhi::DescriptorBufferFunctions::load(device.handle()));
    if (!out.fns_->valid()) return fail("descriptor buffer functions unavailable");

    auto cull = detail::build_compute_kernel(device, *out.fns_, cache, cooked_shader_dir,
                                             "decal_cull", k_cull_bindings, 0, "decal cull");
    if (!cull) return std::unexpected(cull.error());
    out.cull_ = std::make_unique<detail::ComputeKernel>(std::move(*cull));
    auto apply = detail::build_compute_kernel(device, *out.fns_, cache, cooked_shader_dir,
                                              "decal_apply", k_apply_bindings, 0, "decal apply");
    if (!apply) return std::unexpected(apply.error());
    out.apply_ = std::make_unique<detail::ComputeKernel>(std::move(*apply));
    // The descriptor buffers live as long as the pass (one per frame slot,
    // like every other compute pass's): add_to_graph only rewrites them.
    auto cull_set = detail::make_descriptor(device, allocator, *out.fns_, *out.cull_);
    if (!cull_set) return std::unexpected(cull_set.error());
    out.cull_set_ = std::move(*cull_set);
    auto apply_set = detail::make_descriptor(device, allocator, *out.fns_, *out.apply_);
    if (!apply_set) return std::unexpected(apply_set.error());
    out.apply_set_ = std::move(*apply_set);

    const VkDevice vk = device.handle();
    auto sampler = rhi::create_sampler(vk, rhi::SamplerAddress::clamp_to_edge,
                                       material_sampler_max_lod,
                                       std::min(transfer.max_anisotropy, k_max_anisotropy));
    if (!sampler) return std::unexpected(sampler.error());
    out.sampler_ = std::move(*sampler);

    const std::array<std::uint8_t, 4> white{255, 255, 255, 255};
    auto image = rhi::upload_device_image(allocator, transfer, white.data(), white.size(), {1, 1},
                                          VK_FORMAT_R8G8B8A8_UNORM);
    if (!image) return std::unexpected(image.error());
    out.white_ = std::move(*image);
    auto view = rhi::create_image_view(vk, out.white_.handle(), VK_FORMAT_R8G8B8A8_UNORM);
    if (!view) return std::unexpected(view.error());
    out.white_view_ = std::move(*view);

    auto constants = host_buffer(allocator, sizeof(detail::DecalFrameConstants),
                                 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (!constants) return std::unexpected(constants.error());
    out.constants_ = std::move(*constants);
    auto decals = host_buffer(allocator, k_decals_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!decals) return std::unexpected(decals.error());
    out.decals_ = std::move(*decals);
    auto bounds = allocator.create_buffer(
        k_bounds_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VMA_MEMORY_USAGE_AUTO);
    if (!bounds) return std::unexpected(bounds.error());
    out.bounds_ = std::move(*bounds);
    if (auto clusters = out.create_clusters(cache, cooked_shader_dir); !clusters) {
        return std::unexpected(clusters.error());
    }
    return out;
}

std::expected<bool, core::Error> DecalPass::add_to_graph(rhi::RenderGraph& graph,
                                                         GBufferTargets& gbuffer,
                                                         const DecalPassInputs& in) {
    const auto count = static_cast<std::uint32_t>(
        std::min<std::size_t>(in.decals.size(), decal_max_count));
    frame_graph_ = nullptr;
    frame_count_ = 0;
    if (count == 0 || in.extent.width == 0 || in.extent.height == 0) return false;

    detail::DecalFrameConstants c{};
    c.view_proj = in.view_proj;
    c.inv_view_proj = in.inv_view_proj;
    c.camera = glm::vec4(in.camera, 0.0F);
    c.extent = {static_cast<float>(in.extent.width), static_cast<float>(in.extent.height),
                static_cast<float>(count), static_cast<float>((count + 31) / 32)};
    std::memcpy(constants_.mapped(), &c, sizeof(c));
    if (auto f = constants_.flush(0, sizeof(c)); !f) return std::unexpected(f.error());
    std::memcpy(decals_.mapped(), in.decals.data(), sizeof(DecalGpu) * count);
    if (auto f = decals_.flush(0, sizeof(DecalGpu) * count); !f) return std::unexpected(f.error());

    const VkDevice vk = device_->handle();
    const VkDeviceAddress constants_address = rhi::buffer_device_address(vk, constants_);
    const VkDeviceAddress decals_address = rhi::buffer_device_address(vk, decals_);
    const VkDeviceAddress bounds_address = rhi::buffer_device_address(vk, bounds_);
    const auto& cs = cull_->slots;
    cull_set_.write_uniform_buffer(cs[c_frame], constants_address,
                                   sizeof(detail::DecalFrameConstants));
    cull_set_.write_storage_buffer(cs[c_decals], decals_address, k_decals_bytes);
    cull_set_.write_storage_buffer(cs[c_bounds], bounds_address, k_bounds_bytes);

    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const auto& as = apply_->slots;
    apply_set_.write_uniform_buffer(as[a_frame], constants_address,
                                    sizeof(detail::DecalFrameConstants));
    apply_set_.write_storage_buffer(as[a_decals], decals_address, k_decals_bytes);
    apply_set_.write_storage_buffer(as[a_bounds], bounds_address, k_bounds_bytes);
    apply_set_.write_sampler(as[a_sampler], sampler_.handle());
    for (std::uint32_t i = 0; i < decal_max_textures; ++i) {
        const VkImageView v = i < in.textures.size() && in.textures[i] != VK_NULL_HANDLE
                                  ? in.textures[i]
                                  : white_view_.handle();
        views_[i] = v; // the forward passes bind the same table (R24.2)
        apply_set_.write_sampled_image(as[a_textures], v, ro, i);
    }

    const rhi::ResourceHandle bounds = graph.import_buffer("decal_bounds", bounds_.handle(),
                                                           k_bounds_bytes);
    const std::uint32_t groups = (count + k_cull_group - 1) / k_cull_group;
    (void)graph.add_pass("decal_cull", rhi::PassType::compute)
        .writes(bounds, rhi::ResourceUsage::buffer_write_compute)
        .execute([this, groups](rhi::PassContext& ctx) {
            cull_->dispatch(ctx.cmd(), cull_set_, nullptr, groups, 1, 1);
        });

    // The decals' normal target: GBuffer usage, so every later reader treats
    // it as the GBuffer's normal.
    const rhi::ResourceHandle normal_in = gbuffer.normal;
    const rhi::ResourceHandle normal = graph.create_transient_image(
        "gbuffer_normal_decals", gbuffer_normal_format, in.extent,
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    const GBufferTargets targets = gbuffer;
    const VkExtent2D extent = in.extent;
    (void)graph.add_pass("decal_apply", rhi::PassType::compute)
        .reads(bounds, rhi::ResourceUsage::buffer_read_compute)
        .reads(targets.depth, rhi::ResourceUsage::sampled_compute)
        .reads(targets.clearcoat, rhi::ResourceUsage::sampled_compute)
        .reads(normal_in, rhi::ResourceUsage::sampled_compute)
        .writes(targets.albedo, rhi::ResourceUsage::storage_read_write)
        .writes(targets.material, rhi::ResourceUsage::storage_read_write)
        .writes(targets.emissive, rhi::ResourceUsage::storage_read_write)
        .writes(normal, rhi::ResourceUsage::storage_write)
        .execute([this, targets, normal_in, normal, extent](rhi::PassContext& ctx) {
            constexpr VkImageLayout rw = VK_IMAGE_LAYOUT_GENERAL;
            constexpr VkImageLayout read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            const auto& s = apply_->slots;
            apply_set_.write_sampled_image(s[a_depth], ctx.resolve(targets.depth).view, read);
            apply_set_.write_sampled_image(s[a_shading], ctx.resolve(targets.clearcoat).view, read);
            apply_set_.write_storage_image(s[a_albedo], ctx.resolve(targets.albedo).view, rw);
            apply_set_.write_sampled_image(s[a_normal_in], ctx.resolve(normal_in).view, read);
            apply_set_.write_storage_image(s[a_normal], ctx.resolve(normal).view, rw);
            apply_set_.write_storage_image(s[a_material], ctx.resolve(targets.material).view, rw);
            apply_set_.write_storage_image(s[a_emissive], ctx.resolve(targets.emissive).view, rw);
            apply_->dispatch(ctx.cmd(), apply_set_, nullptr,
                             detail::groups_of(extent.width, decal_tile_size),
                             detail::groups_of(extent.height, decal_tile_size), 1);
        });
    gbuffer.normal = normal; // the frame reads the decals' normal from here on
    frame_graph_ = &graph;
    frame_bounds_ = bounds;
    frame_count_ = count;
    return true;
}

} // namespace engine::renderer
