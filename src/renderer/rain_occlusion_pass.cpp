#include "engine/renderer/rain_occlusion_pass.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <utility>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"rain occlusion pass: " + std::move(what)});
}

} // namespace

std::expected<RainOcclusionPass, core::Error>
RainOcclusionPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                          rhi::PipelineCache& cache, const std::string& dir,
                          std::uint32_t frames_in_flight) {
    RainOcclusionPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.format_ = shadow_map_format(device);
    // The map is a depth attachment sampled by compute, vertex and fragment
    // shaders with Load (no filtering).
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(device.physical_device(), out.format_, &props);
    constexpr VkFormatFeatureFlags kNeeded =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if ((props.optimalTilingFeatures & kNeeded) != kNeeded) {
        return fail("the shadow depth format cannot be rendered and sampled");
    }
    out.fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out.fns_.valid()) return fail("descriptor buffer functions unavailable");
    auto empty = rhi::DescriptorSetLayout::create(device, out.fns_, {});
    if (!empty) return std::unexpected(empty.error());
    out.empty_layout_ = std::move(*empty);
    const VkDescriptorSetLayout empty_set = out.empty_layout_.handle();

    auto shader = cache.load(dir + "/shadow.spv");
    if (!shader) return std::unexpected(shader.error());
    const VkVertexInputBindingDescription vbind{0, sizeof(asset::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 1> vattrs{
        {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(asset::Vertex, position)}}};
    const VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(ShadowPushConstants)};
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    info.depth_format = out.format_;
    // As the shadow map: casters above the top plane pancake onto it.
    info.depth_clamp = shadow_pancaking(device);
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.cull_mode = VK_CULL_MODE_NONE;
    info.vertex_bindings = {&vbind, 1};
    info.vertex_attributes = vattrs;
    info.push_constants = {&pc, 1};
    info.set_layouts = {&empty_set, 1};
    auto pipeline = cache.create_graphics_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    out.pipeline_ = std::move(*pipeline);

    for (std::uint32_t i = 0; i < std::max(frames_in_flight, 1U); ++i) {
        Slot slot;
        auto buffer = allocator.create_buffer(
            sizeof(GpuCascades),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!buffer) return std::unexpected(buffer.error());
        slot.cascades = std::move(*buffer);
        out.slots_.push_back(std::move(slot));
    }
    return out;
}

std::expected<RainOcclusionMap, core::Error>
RainOcclusionPass::add_to_graph(rhi::RenderGraph& graph, std::uint32_t slot_index,
                                const weather::RainOcclusionFrame& frame,
                                const InstancedDrawList& casters,
                                std::span<const ShadowCaster> extra_casters) {
    if (!valid()) return fail("not created");
    if (slot_index >= slots_.size()) return fail("frame slot out of range");
    Slot& slot = slots_[slot_index];

    GpuCascades cascades{};
    cascades.view_proj[0] = frame.view_proj();
    cascades.params = {1.0F, 0.0F, 0.0F, 0.0F};
    std::memcpy(slot.cascades.mapped(), &cascades, sizeof(cascades));
    if (auto f = slot.cascades.flush(0, sizeof(cascades)); !f) return std::unexpected(f.error());

    auto address = slot.instances.upload(*device_, *allocator_, casters.instances);
    if (!address) return std::unexpected(address.error());
    slot.instance_address = *address;
    // shadow.slang reads instances through a visible list (R9.4); every
    // caster here was culled on the CPU, so it is the identity.
    const auto count = static_cast<std::uint32_t>(casters.instances.size());
    if (count > slot.visible_capacity) {
        const std::uint32_t capacity = std::max(count, std::max(slot.visible_capacity * 2U, 256U));
        auto buffer = allocator_->create_buffer(
            VkDeviceSize{capacity} * sizeof(VisibleInstanceGpu),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!buffer) return std::unexpected(buffer.error());
        slot.visible = std::move(*buffer);
        slot.visible_capacity = capacity;
        // Fully faded in (no LOD crossfade: these casters are not culled
        // by distance on the GPU).
        auto* entries = static_cast<VisibleInstanceGpu*>(slot.visible.mapped());
        for (std::uint32_t i = 0; i < capacity; ++i) entries[i] = {i, 1.0F};
        if (auto f = slot.visible.flush(); !f) return std::unexpected(f.error());
    }
    const VkDeviceAddress visible_address =
        slot.visible_capacity > 0 ? rhi::buffer_device_address(device_->handle(), slot.visible) : 0;
    slot.draws.clear();
    for (const InstancedDraw& d : casters.draws) {
        if (d.mesh == nullptr || !d.mesh->valid() || d.instance_count == 0) continue;
        if (static_cast<std::size_t>(d.first_instance) + d.instance_count > casters.instances.size()) {
            return fail("draw instance range exceeds the instance array");
        }
        slot.draws.push_back({d.skinned_vertices != VK_NULL_HANDLE ? d.skinned_vertices
                                                                   : d.mesh->vertex_buffer.handle(),
                              d.mesh->index_buffer.handle(), d.mesh->submeshes, d.first_instance,
                              d.instance_count});
    }
    slot.extra.assign(extra_casters.begin(), extra_casters.end());

    RainOcclusionMap out;
    out.frame = frame;
    const VkExtent2D extent{frame.resolution, frame.resolution};
    out.depth = graph.create_transient_image(
        "rain_occlusion", format_, extent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    const rhi::ResourceHandle depth = out.depth;
    const VkDeviceAddress cascades_address =
        rhi::buffer_device_address(device_->handle(), slot.cascades);
    rhi::RenderGraph::PassBuilder pass = graph.add_pass("rain_occlusion", rhi::PassType::graphics);
    pass.writes(depth, rhi::ResourceUsage::depth_attachment);
    // Extra casters (the terrain) draw GPU-written data: their reads order the
    // map after the pass that writes it and make its writes visible.
    for (const ShadowCaster& extra : extra_casters) {
        for (const auto& [resource, usage] : extra.reads) pass.reads(resource, usage);
    }
    (void)pass.execute([this, &slot, depth, extent, cascades_address,
                  visible_address](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            VkRenderingAttachmentInfo att{};
            att.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            att.imageView = ctx.resolve(depth).view;
            att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            att.clearValue.depthStencil = {1.0F, 0};
            VkRenderingInfo rendering{};
            rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            rendering.renderArea = {{0, 0}, extent};
            rendering.layerCount = 1;
            rendering.pDepthAttachment = &att;
            vkCmdBeginRendering(cmd, &rendering);
            VkViewport viewport{};
            viewport.width = static_cast<float>(extent.width);
            viewport.height = static_cast<float>(extent.height);
            viewport.maxDepth = 1.0F;
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            const VkRect2D scissor{{0, 0}, extent};
            vkCmdSetScissor(cmd, 0, 1, &scissor);
            if (!slot.draws.empty()) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
                ShadowPushConstants push{};
                push.cascades = cascades_address;
                push.instances = slot.instance_address;
                push.visible = visible_address;
                push.cascade = 0;
                vkCmdPushConstants(cmd, pipeline_.layout(), VK_SHADER_STAGE_VERTEX_BIT, 0,
                                   sizeof(push), &push);
                for (const Draw& d : slot.draws) {
                    const VkDeviceSize offset = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &d.vertex_buffer, &offset);
                    vkCmdBindIndexBuffer(cmd, d.index_buffer, 0, VK_INDEX_TYPE_UINT32);
                    for (const asset::SubMesh& sm : d.submeshes) {
                        vkCmdDrawIndexed(cmd, sm.index_count, d.instance_count, sm.index_offset, 0,
                                         d.first_instance);
                    }
                }
            }
            for (const ShadowCaster& extra : slot.extra) {
                if (extra) extra.record(cmd, 0, cascades_address);
            }
            vkCmdEndRendering(cmd);
        });
    return out;
}

} // namespace engine::renderer
