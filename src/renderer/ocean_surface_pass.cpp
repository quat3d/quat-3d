// OceanSurfacePass — see include/engine/renderer/ocean_surface_pass.hpp.

#include "engine/renderer/ocean_surface_pass.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "compute_kernel.hpp"
#include "engine/renderer/ocean_wake_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/graphics_pipeline.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/terrain/cdlod.hpp"
#include "gi_binding.hpp"
#include "media_binding.hpp"

namespace engine::renderer {

namespace {

constexpr VkShaderStageFlags k_stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
constexpr std::uint32_t k_max_patches = 16384;
constexpr float k_prefilter_max_lod = 4.0F; // ibl_pass.hpp: prefiltered mip count - 1

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"ocean surface: " + std::move(what)});
}

// The resources ocean_surface.slang declares, bound by name (slots from its
// reflection); `Slot` indexes slots_.
enum Slot : std::size_t {
    s_frame, s_patches, s_displacement, s_derivatives, s_turbulence, s_ocean_sampler,
    s_scene_color, s_scene_depth, s_screen_sampler, s_irradiance, s_prefiltered, s_ibl_sampler,
    s_media, s_media_ap, s_media_fog, s_media_transmittance, s_media_irradiance,
    s_gi_volume, s_gi_irradiance, s_gi_visibility, s_gi_probe_data, s_wake_foam, s_count
};
constexpr std::array<rhi::BindingRequest, s_count> k_resources{{
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_patches", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_displacement", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_derivatives", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_turbulence", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_ocean_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_scene_color", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_scene_depth", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_screen_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_prefiltered", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_ibl_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_media", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_media_ap", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_media_fog", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_media_transmittance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_media_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    // The radiance cache (R15.2): constants, irradiance, visibility, probe data.
    {"g_gi_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_gi_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_gi_visibility", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_gi_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_wake_foam", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE}, // interaction foam (R16.3)
}};

std::vector<std::uint16_t> patch_indices() {
    const std::uint32_t q = k_ocean_patch_quads;
    const std::uint32_t row = q + 1;
    std::vector<std::uint16_t> out;
    out.reserve(static_cast<std::size_t>(q) * q * 6);
    for (std::uint32_t z = 0; z < q; ++z) {
        for (std::uint32_t x = 0; x < q; ++x) {
            const auto i = static_cast<std::uint16_t>(z * row + x);
            const auto r = static_cast<std::uint16_t>(row);
            // Alternate the diagonal so the triangulation is symmetric.
            if (((x + z) & 1U) == 0) {
                out.insert(out.end(), {i, static_cast<std::uint16_t>(i + r), static_cast<std::uint16_t>(i + 1),
                                       static_cast<std::uint16_t>(i + 1), static_cast<std::uint16_t>(i + r),
                                       static_cast<std::uint16_t>(i + r + 1)});
            } else {
                out.insert(out.end(), {i, static_cast<std::uint16_t>(i + r + 1), static_cast<std::uint16_t>(i + 1),
                                       i, static_cast<std::uint16_t>(i + r), static_cast<std::uint16_t>(i + r + 1)});
            }
        }
    }
    return out;
}

std::expected<rhi::GpuBuffer, core::Error> host_buffer(rhi::GpuAllocator& allocator, VkDeviceSize bytes,
                                                       VkBufferUsageFlags usage) {
    return allocator.create_buffer(bytes, usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                   VMA_MEMORY_USAGE_AUTO,
                                   VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                       VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

} // namespace

glm::mat4 eye_relative_view_proj(const glm::mat4& view_proj, const glm::dvec3& eye) {
    return glm::mat4(glm::dmat4(view_proj) * glm::translate(glm::dmat4(1.0), eye));
}

glm::vec2 ocean_uv_offset(glm::dvec2 eye_xz, float patch_m, std::uint32_t resolution) {
    const glm::dvec2 uv = eye_xz / static_cast<double>(patch_m) + 0.5 / static_cast<double>(resolution);
    return glm::vec2(uv - glm::floor(uv));
}

OceanSurfacePass::OceanSurfacePass() = default;
OceanSurfacePass::OceanSurfacePass(OceanSurfacePass&&) noexcept = default;
OceanSurfacePass& OceanSurfacePass::operator=(OceanSurfacePass&&) noexcept = default;
OceanSurfacePass::~OceanSurfacePass() = default;

std::expected<OceanSurfacePass, core::Error>
OceanSurfacePass::create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
                         const rhi::TransferContext& transfer, const std::string& cooked_shader_dir) {
    OceanSurfacePass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.db_fns_ = std::make_unique<rhi::DescriptorBufferFunctions>(
        rhi::DescriptorBufferFunctions::load(device.handle()));
    if (!out.db_fns_->valid()) return fail("descriptor buffer functions unavailable");

    auto media = detail::MediaBinding::create(device, allocator);
    if (!media) return std::unexpected(media.error());
    out.media_ = std::move(*media);
    auto gi = detail::GiBinding::create(device, allocator);
    if (!gi) return std::unexpected(gi.error());
    out.gi_ = std::move(*gi);

    auto shader = cache.load(cooked_shader_dir + "/ocean_surface.spv");
    if (!shader) return std::unexpected(shader.error());
    auto b = rhi::reflected_bindings((*shader)->reflection, k_resources, k_stages);
    if (!b) return fail(b.error().message);
    static_assert(std::tuple_size_v<decltype(out.slots_)> == s_count);
    for (std::size_t i = 0; i < s_count; ++i) out.slots_[i] = (*b)[i].binding;
    auto layout = rhi::DescriptorSetLayout::create(device, *out.db_fns_, *b);
    if (!layout) return std::unexpected(layout.error());
    out.layout_ = std::make_unique<rhi::DescriptorSetLayout>(std::move(*layout));
    auto set = rhi::DescriptorBuffer::create(device, allocator, *out.db_fns_, *out.layout_);
    if (!set) return std::unexpected(set.error());
    out.set_ = std::move(*set);
    const std::array<VkFormat, 2> color_formats{hdr_color_format, velocity_format};
    const VkDescriptorSetLayout set_layout = out.layout_->handle();
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    info.color_formats = color_formats;
    info.depth_format = gbuffer_depth_format;
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.depth_write = true;
    info.cull_mode = VK_CULL_MODE_NONE; // wave backs show near steep crests
    info.set_layouts = {&set_layout, 1};
    auto pipeline = cache.create_graphics_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    out.pipeline_ = std::move(*pipeline);

    auto frame = host_buffer(allocator, sizeof(OceanSurfaceFrameGpu), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (!frame) return std::unexpected(frame.error());
    out.frame_ = std::move(*frame);
    auto patches = host_buffer(allocator, VkDeviceSize{k_max_patches} * sizeof(glm::vec4),
                               VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!patches) return std::unexpected(patches.error());
    out.patches_ = std::move(*patches);
    const std::vector<std::uint16_t> idx = patch_indices();
    auto ib = rhi::upload_device_buffer(allocator, transfer, idx.data(), idx.size() * sizeof(std::uint16_t),
                                        VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    if (!ib) return std::unexpected(ib.error());
    out.indices_ = std::move(*ib);

    auto ocean_sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::repeat, 16,
                                             std::min(transfer.max_anisotropy, 8.0F));
    if (!ocean_sampler) return std::unexpected(ocean_sampler.error());
    out.ocean_sampler_ = std::move(*ocean_sampler);
    auto screen_sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::clamp_to_edge, 1);
    if (!screen_sampler) return std::unexpected(screen_sampler.error());
    out.screen_sampler_ = std::move(*screen_sampler);
    auto fallback = IblMaps::create_fallback(device, allocator);
    if (!fallback) return std::unexpected(fallback.error());
    out.fallback_ibl_ = std::move(*fallback);
    // The interaction foam map's stand-in (R16.3): one cleared texel, left
    // where the shader samples (it is never read while flags.z is 0).
    auto empty = allocator.create_image(ocean_wake_format, {1, 1},
                                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!empty) return std::unexpected(empty.error());
    out.wake_empty_ = std::move(*empty);
    auto empty_view = rhi::create_image_view(device.handle(), out.wake_empty_.handle(), ocean_wake_format,
                                             VK_IMAGE_ASPECT_COLOR_BIT);
    if (!empty_view) return std::unexpected(empty_view.error());
    out.wake_empty_view_ = std::move(*empty_view);
    if (auto r = detail::submit_blocking(device, "ocean wake stand-in", [img = out.wake_empty_.handle()](VkCommandBuffer cmd) {
            detail::image_barrier(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                  VK_ACCESS_2_TRANSFER_WRITE_BIT);
            const VkClearColorValue zero{{0.0F, 0.0F, 0.0F, 0.0F}};
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
            detail::image_barrier(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                  VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        });
        !r) {
        return std::unexpected(r.error());
    }
    return out;
}

std::expected<void, core::Error> OceanSurfacePass::ensure_snapshots(VkExtent2D extent) {
    if (scene_color_.handle() != VK_NULL_HANDLE && snapshot_extent_.width == extent.width &&
        snapshot_extent_.height == extent.height) {
        return {};
    }
    auto color = allocator_->create_image(hdr_color_format, extent,
                                          VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!color) return std::unexpected(color.error());
    auto color_view = rhi::create_image_view(device_->handle(), color->handle(), hdr_color_format);
    if (!color_view) return std::unexpected(color_view.error());
    auto depth = allocator_->create_image(gbuffer_depth_format, extent,
                                          VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!depth) return std::unexpected(depth.error());
    auto depth_view = rhi::create_image_view(device_->handle(), depth->handle(), gbuffer_depth_format,
                                             VK_IMAGE_ASPECT_DEPTH_BIT);
    if (!depth_view) return std::unexpected(depth_view.error());
    scene_color_ = std::move(*color);
    scene_color_view_ = std::move(*color_view);
    scene_depth_ = std::move(*depth);
    scene_depth_view_ = std::move(*depth_view);
    snapshot_extent_ = extent;
    return {};
}

std::expected<void, core::Error> OceanSurfacePass::add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle hdr,
                                                                rhi::ResourceHandle velocity,
                                                                rhi::ResourceHandle depth, VkExtent2D extent,
                                                                const OceanSurfaceInputs& in) {
    patch_count_ = 0;
    if (!valid()) return fail("pass not created");
    if (in.sim == nullptr || !in.sim->valid()) return fail("no ocean simulation output");
    if (auto r = ensure_snapshots(extent); !r) return r;

    // ---- patches ----
    const glm::mat4 vp_rel = eye_relative_view_proj(in.view_proj, in.eye);
    const OceanLodLevels levels = ocean_lod_levels(in.lod);
    OceanLodView view;
    view.eye = in.eye;
    view.sea_level = in.sea_level;
    view.wave_extent_m = in.wave_extent_m;
    view.frustum = terrain::cdlod_frustum_planes(vp_rel);
    const std::vector<OceanPatch> patches = ocean_select(levels, view);
    patch_count_ = static_cast<std::uint32_t>(std::min<std::size_t>(patches.size(), k_max_patches));
    auto* dst = static_cast<glm::vec4*>(patches_.mapped());
    for (std::uint32_t i = 0; i < patch_count_; ++i) {
        const OceanPatch& p = patches[i];
        dst[i] = glm::vec4(p.corner_rel, p.cell, static_cast<float>(p.level));
    }
    if (patch_count_ > 0) {
        if (auto f = patches_.flush(0, VkDeviceSize{patch_count_} * sizeof(glm::vec4)); !f) return f;
    }

    // ---- frame constants ----
    OceanSurfaceFrameGpu f;
    f.view_proj = vp_rel;
    f.inv_view_proj = glm::mat4(glm::inverse(glm::dmat4(vp_rel)));
    f.prev_view_proj = eye_relative_view_proj(in.motion.prev_view_proj, in.eye);
    f.jitter = glm::vec4(in.motion.jitter_ndc, 0.0F, 0.0F);
    f.eye = glm::vec4(glm::vec3(in.eye), in.sea_level - static_cast<float>(in.eye.y));
    f.lod = glm::vec4(levels.range0_m, levels.morph_start, in.wave_extent_m, k_prefilter_max_lod);
    const OceanSimOutput& sim = *in.sim;
    for (int c = 0; c < 3; ++c) {
        const float patch = sim.patch_m[c];
        f.cascade[static_cast<std::size_t>(c)] =
            glm::vec4(ocean_uv_offset(glm::dvec2(in.eye.x, in.eye.z), patch, sim.resolution), 1.0F / patch,
                      patch / static_cast<float>(sim.resolution));
    }
    f.sun_dir = glm::vec4(glm::normalize(glm::vec3(in.light.direction)), in.pre_exposure);
    f.sun_color = glm::vec4(glm::vec3(in.light.color) * in.light.color.w, std::max(in.ibl_intensity, 0.0F));
    f.ambient = glm::vec4(glm::vec3(in.light.ambient), std::clamp(in.look.roughness, 0.0F, 1.0F));
    f.absorption = glm::vec4(in.look.absorption, in.look.subsurface);
    f.scattering = glm::vec4(in.look.scattering, in.look.foam);
    f.screen = glm::vec4(1.0F / static_cast<float>(extent.width), 1.0F / static_cast<float>(extent.height),
                         static_cast<float>(extent.width), static_cast<float>(extent.height));
    const bool wake = in.wake != nullptr && in.wake->valid();
    f.flags = glm::vec4(in.reflections ? 1.0F : 0.0F, in.ibl.valid() ? 1.0F : 0.0F, wake ? 1.0F : 0.0F, 0.0F);
    if (wake) {
        // The map's corner relative to the eye, in double precision (the
        // shader works eye-relative).
        const glm::dvec2 corner = glm::dvec2(in.wake->origin) * static_cast<double>(water::k_wake_foam_texel_m);
        const double size = static_cast<double>(in.wake->resolution) * water::k_wake_foam_texel_m;
        f.wake = glm::vec4(glm::vec2(corner - glm::dvec2(in.eye.x, in.eye.z)), static_cast<float>(1.0 / size),
                           std::clamp(in.look.wake_foam, 0.0F, 4.0F));
    }
    std::memcpy(frame_.mapped(), &f, sizeof(f));
    if (auto fl = frame_.flush(0, sizeof(f)); !fl) return fl;

    // ---- the opaque scene the water refracts and reflects ----
    const rhi::ResourceHandle color_copy = graph.import_image(
        "ocean_scene_color", scene_color_.handle(), scene_color_view_.handle(), hdr_color_format, extent,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    const rhi::ResourceHandle depth_copy = graph.import_image(
        "ocean_scene_depth", scene_depth_.handle(), scene_depth_view_.handle(), gbuffer_depth_format, extent,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    (void)graph.add_pass("ocean_scene_copy", rhi::PassType::transfer)
        .reads(hdr, rhi::ResourceUsage::transfer_src)
        .reads(depth, rhi::ResourceUsage::transfer_src)
        .writes(color_copy, rhi::ResourceUsage::transfer_dst)
        .writes(depth_copy, rhi::ResourceUsage::transfer_dst)
        .execute([hdr, depth, extent, c = scene_color_.handle(), d = scene_depth_.handle()](rhi::PassContext& ctx) {
            VkImageCopy region{};
            region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.extent = {extent.width, extent.height, 1};
            vkCmdCopyImage(ctx.cmd(), ctx.resolve(hdr).image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, c,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            vkCmdCopyImage(ctx.cmd(), ctx.resolve(depth).image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, d,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        });

    // ---- descriptors ----
    auto mf = media_->prepare(graph, in.media, extent);
    if (!mf) return std::unexpected(mf.error());
    const detail::MediaBinding::Frame media_frame = *mf;
    const IblViewSet ibl = in.ibl.valid() ? in.ibl : fallback_ibl_.views();
    const auto& sl = slots_;
    const VkDevice dev = device_->handle();
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    set_.write_uniform_buffer(sl[s_frame], rhi::buffer_device_address(dev, frame_), sizeof(f));
    set_.write_storage_buffer(sl[s_patches], rhi::buffer_device_address(dev, patches_),
                              patches_.size());
    set_.write_sampled_image(sl[s_displacement], sim.displacement_view, ro);
    set_.write_sampled_image(sl[s_derivatives], sim.derivatives_view, ro);
    set_.write_sampled_image(sl[s_turbulence], sim.turbulence_view, ro);
    set_.write_sampler(sl[s_ocean_sampler], ocean_sampler_.handle());
    set_.write_sampled_image(sl[s_scene_color], scene_color_view_.handle(), ro);
    set_.write_sampled_image(sl[s_scene_depth], scene_depth_view_.handle(), ro);
    set_.write_sampler(sl[s_screen_sampler], screen_sampler_.handle());
    set_.write_sampled_image(sl[s_irradiance], ibl.irradiance, ro);
    set_.write_sampled_image(sl[s_prefiltered], ibl.prefiltered, ro);
    set_.write_sampler(sl[s_ibl_sampler], ibl.sampler);
    const detail::MediaSlots media_slots{sl[s_media], sl[s_media_ap], sl[s_media_fog],
                                         sl[s_media_transmittance], sl[s_media_irradiance]};
    set_.write_sampled_image(sl[s_wake_foam], wake ? in.wake->view : wake_empty_view_.handle(), ro);
    media_->write_static(set_, media_slots, media_frame);

    auto pass = graph.add_pass("ocean_surface", rhi::PassType::graphics);
    pass.writes(hdr, rhi::ResourceUsage::color_attachment)
        .writes(velocity, rhi::ResourceUsage::color_attachment)
        .writes(depth, rhi::ResourceUsage::depth_attachment)
        .reads(color_copy, rhi::ResourceUsage::sampled)
        .reads(depth_copy, rhi::ResourceUsage::sampled)
        .reads(sim.displacement, rhi::ResourceUsage::sampled_graphics)
        .reads(sim.derivatives, rhi::ResourceUsage::sampled)
        .reads(sim.turbulence, rhi::ResourceUsage::sampled);
    if (wake) pass.reads(in.wake->foam, rhi::ResourceUsage::sampled);
    detail::MediaBinding::declare(pass, media_frame, rhi::ResourceUsage::sampled);
    const detail::GiSlots gi_slots{sl[s_gi_volume], sl[s_gi_irradiance], sl[s_gi_visibility],
                                   sl[s_gi_probe_data], detail::k_gi_unbound};
    detail::GiBinding::declare(pass, in.gi, gi_slots, rhi::ResourceUsage::sampled);
    pass.execute([this, hdr, velocity, depth, extent, media_frame, media_slots, gi_slots,
                  gi = in.gi, count = patch_count_](rhi::PassContext& ctx) {
        const VkCommandBuffer cmd = ctx.cmd();
        detail::MediaBinding::write_volumes(set_, media_slots, media_frame, ctx);
        gi_->write(set_, gi_slots, gi, ctx);
        std::array<VkRenderingAttachmentInfo, 2> color{};
        for (std::size_t i = 0; i < color.size(); ++i) {
            color[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            color[i].imageView = ctx.resolve(i == 0 ? hdr : velocity).view;
            color[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            color[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        }
        VkRenderingAttachmentInfo depth_att{};
        depth_att.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth_att.imageView = ctx.resolve(depth).view;
        depth_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth_att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo rendering{};
        rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering.renderArea = {{0, 0}, extent};
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = static_cast<std::uint32_t>(color.size());
        rendering.pColorAttachments = color.data();
        rendering.pDepthAttachment = &depth_att;
        vkCmdBeginRendering(cmd, &rendering);
        VkViewport viewport{};
        viewport.width = static_cast<float>(extent.width);
        viewport.height = static_cast<float>(extent.height);
        viewport.maxDepth = 1.0F;
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        const VkRect2D scissor{{0, 0}, extent};
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        if (count > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
            set_.bind(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.layout(), 0);
            vkCmdBindIndexBuffer(cmd, indices_.handle(), 0, VK_INDEX_TYPE_UINT16);
            vkCmdDrawIndexed(cmd, k_ocean_patch_quads * k_ocean_patch_quads * 6, count, 0, 0, 0);
        }
        vkCmdEndRendering(cmd);
    });
    return {};
}

} // namespace engine::renderer
