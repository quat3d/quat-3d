// TerrainPass's pick pass (render.pick, ROADMAP A14.1, #333): this frame's
// camera selection of patches again, into the pick targets — see
// TerrainPass::add_pick_to_graph and engine/renderer/pick_pass.hpp.

#include <array>

#include "engine/renderer/terrain_pass.hpp"
#include "terrain_pass_internal.hpp"

namespace engine::renderer {

std::expected<void, core::Error> TerrainPass::add_pick_to_graph(rhi::RenderGraph& graph,
                                                                const PickTargets& t,
                                                                const glm::mat4& pick_vp) {
    if (!pick_frame_.drawn) return {};
    if (auto ok = prepare_pick(); !ok) return ok;
    terrain_detail::TerrainDrawPush base{};
    base.view_proj = TerrainCdlod::relative(pick_vp, pick_frame_.camera_pos);
    base.prev_view_proj = base.view_proj; // the pick writes no velocity
    base.camera = pick_frame_.camera;
    base.shade = pick_frame_.shade;
    const TerrainCdlod::Outputs out = cdlod_.outputs();
    graph.add_pass("pick_terrain", rhi::PassType::graphics)
        .reads(out.draws, rhi::ResourceUsage::buffer_read_indirect)
        .reads(out.patches, rhi::ResourceUsage::buffer_read_vertex)
        .reads(out.offsets, rhi::ResourceUsage::buffer_read_vertex)
        .writes(t.id, rhi::ResourceUsage::color_attachment)
        .writes(t.normal, rhi::ResourceUsage::color_attachment)
        .writes(t.depth, rhi::ResourceUsage::depth_attachment)
        .execute([this, t, base](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            const auto attachment = [](VkImageView view, VkImageLayout layout) {
                VkRenderingAttachmentInfo ai{};
                ai.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                ai.imageView = view;
                ai.imageLayout = layout;
                ai.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; // over the mesh pick
                ai.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                return ai;
            };
            const std::array<VkRenderingAttachmentInfo, 2> colors{
                attachment(ctx.resolve(t.id).view, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
                attachment(ctx.resolve(t.normal).view, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)};
            const VkRenderingAttachmentInfo depth =
                attachment(ctx.resolve(t.depth).view, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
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

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pick_pipeline_.handle());
            for (const auto& [bucket, set] : buckets_) {
                cdlod_.bind(cmd, pick_pipeline_.layout(), draw_set_, set);
                terrain_detail::TerrainDrawPush push = base;
                push.draw = glm::uvec4(cdlod_view_camera, bucket, 0U, 0U);
                vkCmdPushConstants(cmd, pick_pipeline_.layout(), terrain_detail::kStages, 0,
                                   sizeof(push), &push);
                cdlod_.draw(cmd, cdlod_view_camera, bucket);
            }
            vkCmdEndRendering(cmd);
        });
    return {};
}

} // namespace engine::renderer
