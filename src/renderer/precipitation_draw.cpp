// PrecipitationPass's draw pass (R13.2): far haze and sheets, the lightning
// bolt, the particles and the splashes, in one rendering scope over the lit
// HDR. See precipitation_pass.hpp.

#include <algorithm>
#include <array>
#include <cstdint>

#include "engine/rhi/device.hpp"
#include "precipitation_internal.hpp"

namespace engine::renderer {

namespace {

namespace w = weather;

constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

void push(VkCommandBuffer cmd, const rhi::ManagedPipeline& p, const PrecipitationDrawPush& value) {
    vkCmdPushConstants(cmd, p.layout(), kStages, 0, sizeof(value), &value);
}

} // namespace

std::expected<rhi::ResourceHandle, core::Error>
declare_precipitation_draw(PrecipitationPass::State& s, PrecipitationSlot& slot,
                           rhi::RenderGraph& graph, const PrecipitationFrame& frame,
                           const PrecipitationTargets& targets, rhi::ResourceHandle particles,
                           rhi::ResourceHandle occlusion, std::uint32_t bolt_segments) {
    const VkDevice vk = s.device->handle();
    const auto& b = s.draw_slots;
    rhi::DescriptorBuffer& set = slot.draw_set;
    set.write_uniform_buffer(b[pd_frame].binding, rhi::buffer_device_address(vk, slot.frame),
                             sizeof(PrecipitationFrameGpu));
    set.write_storage_buffer(b[pd_particles].binding,
                             rhi::buffer_device_address(vk, s.particle_buffer),
                             VkDeviceSize{w::k_precipitation_capacity} * sizeof(w::PrecipitationParticle));
    set.write_storage_buffer(b[pd_bolt].binding, rhi::buffer_device_address(vk, slot.bolt),
                             VkDeviceSize{w::k_bolt_max_segments} * sizeof(BoltSegmentGpu));
    const IblViewSet ibl = targets.ibl.valid() ? targets.ibl : s.fallback_ibl.views();
    set.write_sampled_image(b[pd_irradiance].binding, ibl.irradiance,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    set.write_sampler(b[pd_sampler].binding, s.sampler.handle());
    const ClusteredLightBuffers lights =
        targets.lights.valid() ? targets.lights.buffers : s.empty_lights.buffers();
    write_clustered_light_descriptors(set,
                                      {b[pd_cluster_params].binding, b[pd_lights].binding,
                                       b[pd_cluster_grid].binding, b[pd_cluster_indices].binding},
                                      lights);
    if (!s.gi) {
        auto gi = detail::GiBinding::create(*s.device, *s.allocator);
        if (!gi) return std::unexpected(gi.error());
        s.gi = std::move(*gi);
    }
    const detail::GiSlots gi_slots{b[pd_gi_volume].binding, b[pd_gi_irradiance].binding,
                                   b[pd_gi_visibility].binding, b[pd_gi_probe_data].binding,
                                   detail::k_gi_unbound};

    const float intensity = std::clamp(frame.intensity, 0.0F, 1.0F);
    const std::array<std::uint32_t, 2> active{w::active_particles(w::k_near_layer, intensity),
                                              w::active_particles(w::k_mid_layer, intensity)};
    const std::array<std::uint32_t, 2> base{0U, w::k_near_layer.capacity};
    const bool splashes = intensity > 0.0F && frame.splash_density > 0.0F;
    const bool far_layer = intensity > 0.0F; // haze always; sheets per frame.far_layer
    const bool bolt = bolt_segments > 0 && frame.bolt_flash > 0.0F;
    if (!far_layer && !bolt && active[0] == 0 && active[1] == 0) return rhi::ResourceHandle{};

    using U = rhi::ResourceUsage;
    const rhi::ResourceHandle reactive = graph.create_transient_image(
        "precipitation_reactive", precipitation_reactive_format, frame.extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT); // read back by tools and tests
    auto pass = graph.add_pass("precipitation_draw", rhi::PassType::graphics);
    pass.reads(particles, U::buffer_read_vertex)
        .reads(occlusion, U::sampled_graphics)
        .reads(targets.depth, U::depth_read)
        .writes(targets.hdr, U::color_attachment)
        .writes(reactive, U::color_attachment);
    read_clustered_lights(pass, targets.lights, U::buffer_read_vertex);
    detail::GiBinding::declare(pass, targets.gi, gi_slots, U::sampled_graphics);
    pass.execute([&s, &set, gi = targets.gi, gi_slots, depth = targets.depth,
                  hdr = targets.hdr, reactive, occlusion,
                  extent = frame.extent, active, base, splashes, far_layer, bolt, bolt_segments,
                  flash = frame.bolt_flash](rhi::PassContext& ctx) {
        constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        const VkImageView depth_view = ctx.resolve(depth).view;
        s.gi->write(set, gi_slots, gi, ctx);
        set.write_sampled_image(s.draw_slots[pd_occlusion].binding, ctx.resolve(occlusion).view, ro);
        set.write_sampled_image(s.draw_slots[pd_depth].binding, depth_view,
                                VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL);
        const VkCommandBuffer cmd = ctx.cmd();

        VkRenderingAttachmentInfo color{};
        color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        color.imageView = ctx.resolve(hdr).view;
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        std::array<VkRenderingAttachmentInfo, 2> colors{color, color};
        colors[1].imageView = ctx.resolve(reactive).view;
        colors[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colors[1].clearValue.color = {{0.0F, 0.0F, 0.0F, 0.0F}};
        VkRenderingAttachmentInfo depth_att{};
        depth_att.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth_att.imageView = depth_view;
        depth_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
        depth_att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth_att.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
        VkRenderingInfo info{};
        info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        info.renderArea = {{0, 0}, extent};
        info.layerCount = 1;
        info.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
        info.pColorAttachments = colors.data();
        info.pDepthAttachment = &depth_att;
        vkCmdBeginRendering(cmd, &info);
        VkViewport viewport{};
        viewport.width = static_cast<float>(extent.width);
        viewport.height = static_cast<float>(extent.height);
        viewport.maxDepth = 1.0F;
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        const VkRect2D scissor{{0, 0}, extent};
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        const auto use = [&](const rhi::ManagedPipeline& p) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.handle());
            set.bind(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout(), 0);
        };
        if (far_layer) {
            use(s.far_layer);
            push(cmd, s.far_layer, {0, 0, flash, 0});
            vkCmdDraw(cmd, 3, 1, 0, 0);
        }
        if (bolt) {
            use(s.bolt);
            push(cmd, s.bolt, {0, bolt_segments, flash, 0});
            vkCmdDraw(cmd, 6, bolt_segments, 0, 0);
        }
        use(s.particles);
        // Mid layer first: farther on average, so the near streaks blend over it.
        for (const std::uint32_t k : {1U, 0U}) {
            if (active[k] == 0) continue;
            push(cmd, s.particles, {k, active[k], flash, 0});
            vkCmdDraw(cmd, 6, active[k], 0, base[k]);
        }
        if (splashes) {
            use(s.splashes);
            push(cmd, s.splashes, {0, w::k_splash_slots, flash, 0});
            vkCmdDraw(cmd, 6, w::k_splash_slots, 0, 0);
        }
        vkCmdEndRendering(cmd);
    });
    return reactive;
}

} // namespace engine::renderer
