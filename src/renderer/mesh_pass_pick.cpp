// MeshPass's pick pass (render.pick, ROADMAP A14.1, #333): the frame's
// opaque draws again, into the pick targets — see
// engine/renderer/pick_pass.hpp and MeshPass::add_pick_to_graph.

#include <array>
#include <cstddef>
#include <limits>

#include "engine/renderer/mesh_pass.hpp"
#include "mesh_pass_internal.hpp"

namespace engine::renderer {

namespace {

using mesh_pass_detail::k_draw_push_begin;
using mesh_pass_detail::k_draw_push_end;
using mesh_pass_detail::k_push_stages;
using mesh_pass_detail::k_wind_push_offset;

[[nodiscard]] VkRenderingAttachmentInfo load_attachment(VkImageView view, VkImageLayout layout) {
    VkRenderingAttachmentInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    ai.imageView = view;
    ai.imageLayout = layout;
    ai.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; // add_pick_targets cleared them
    ai.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    return ai;
}

} // namespace

std::expected<void, core::Error> MeshPass::add_pick_to_graph(rhi::RenderGraph& graph,
                                                             const PickTargets& t,
                                                             const glm::mat4& pick_vp) {
    if (auto ok = prepare_pick(); !ok) return ok;
    pick_materials_.begin_frame();
    // The pick twin of each frame draw: an authored material's own pick
    // program when it is built, else the built-in program of the draw's alpha
    // mode (opaque or alpha-tested). Every visible draw is drawn: a pick never
    // passes through a surface the frame shows.
    struct PickDraw {
        const FrameDraw*            draw = nullptr;
        const rhi::ManagedPipeline* pipeline = nullptr;
        const rhi::ManagedPipeline* fade_pipeline = nullptr;
    };
    const auto builtin = [this](GBufferAlphaMode alpha, bool dithered) -> const rhi::ManagedPipeline* {
        const auto it = pick_pipelines_.find(GBufferVariant{{}, alpha, dithered});
        return it != pick_pipelines_.end() ? &it->second : nullptr;
    };
    std::vector<PickDraw> draws;
    draws.reserve(frame_draws_.size());
    for (const FrameDraw& fd : frame_draws_) {
        const bool authored =
            !fd.module.empty() && fd.pipeline != nullptr && fd.pipeline == materials_.find(fd.module);
        const auto choice = mesh_pass_detail::choose_pick(
            authored ? pick_materials_.find(fd.module) : nullptr, builtin(fd.alpha, false),
            builtin(fd.alpha, true), fd.fade_pipeline != nullptr);
        if (choice.solid != nullptr) draws.push_back(PickDraw{&fd, choice.solid, choice.fade});
    }

    GBufferPushConstants push = frame_push_;
    push.view_proj = pick_vp;
    auto pass = graph.add_pass("pick_meshes", rhi::PassType::graphics);
    culler_.declare_reads(pass);
    // R14.2: bending draws are picked where the GBuffer drew them.
    if (frame_wind_.active()) pass.reads(frame_wind_.buffer, rhi::ResourceUsage::buffer_read_vertex);
    pass.writes(t.id, rhi::ResourceUsage::color_attachment)
        .writes(t.normal, rhi::ResourceUsage::color_attachment)
        .writes(t.depth, rhi::ResourceUsage::depth_attachment)
        .execute([this, t, push, draws = std::move(draws)](rhi::PassContext& ctx) mutable {
            const VkCommandBuffer cmd = ctx.cmd();
            const std::array<VkRenderingAttachmentInfo, 2> colors{
                load_attachment(ctx.resolve(t.id).view, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
                load_attachment(ctx.resolve(t.normal).view,
                                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)};
            const VkRenderingAttachmentInfo depth =
                load_attachment(ctx.resolve(t.depth).view, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
            VkRenderingInfo rendering{};
            rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            rendering.renderArea = {{0, 0}, t.extent};
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
            rendering.pColorAttachments = colors.data();
            rendering.pDepthAttachment = &depth;
            vkCmdBeginRendering(cmd, &rendering);

            VkViewport viewport{};
            viewport.width = static_cast<float>(t.extent.width);
            viewport.height = static_cast<float>(t.extent.height);
            viewport.maxDepth = 1.0F;
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            const VkRect2D scissor{{0, 0}, t.extent};
            vkCmdSetScissor(cmd, 0, 1, &scissor);

            // As the GBuffer pass records them (mesh_pass.cpp): the culled
            // instances through the indirect commands, solid then fading.
            const rhi::ManagedPipeline* bound = nullptr;
            std::uint32_t bound_descriptor = std::numeric_limits<std::uint32_t>::max();
            const auto record = [&](const FrameDraw& fd, const rhi::ManagedPipeline* pipeline,
                                    CullHalf half) {
                const bool draw_push_changed = fd.prev_positions != push.prev_positions;
                const bool wind_push_changed = fd.wind_draw != push.wind_draw;
                push.prev_positions = fd.prev_positions;
                push.has_prev_positions = fd.prev_positions != 0 ? 1U : 0U;
                push.wind_draw = fd.wind_draw;
                const bool program_changed = pipeline != bound;
                if (program_changed) {
                    bound = pipeline;
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound->handle());
                    vkCmdPushConstants(cmd, bound->layout(), k_push_stages, 0, sizeof(push),
                                       &push);
                    bound_descriptor = std::numeric_limits<std::uint32_t>::max();
                } else if (draw_push_changed) {
                    vkCmdPushConstants(cmd, bound->layout(), k_push_stages, k_draw_push_begin,
                                       k_draw_push_end - k_draw_push_begin,
                                       reinterpret_cast<const std::byte*>(&push) +
                                           k_draw_push_begin);
                }
                if (!program_changed && wind_push_changed) {
                    vkCmdPushConstants(cmd, bound->layout(), k_push_stages, k_wind_push_offset,
                                       sizeof(push.wind_draw), &push.wind_draw);
                }
                if (fd.descriptor_index != bound_descriptor) {
                    frame_descriptors_[fd.descriptor_index].bind(
                        cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound->layout(), 0);
                    bound_descriptor = fd.descriptor_index;
                }
                const VkDeviceSize offset = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &fd.vertex_buffer, &offset);
                vkCmdBindIndexBuffer(cmd, fd.index_buffer, 0, VK_INDEX_TYPE_UINT32);
                culler_.draw(cmd, 0, fd.draw, half);
            };
            for (const PickDraw& pd : draws) record(*pd.draw, pd.pipeline, CullHalf::solid);
            for (const PickDraw& pd : draws) {
                if (pd.fade_pipeline != nullptr) {
                    record(*pd.draw, pd.fade_pipeline, CullHalf::fading);
                }
            }
            vkCmdEndRendering(cmd);
        });
    return {};
}

} // namespace engine::renderer
