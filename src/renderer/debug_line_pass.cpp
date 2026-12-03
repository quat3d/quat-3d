#include "engine/renderer/debug_line_pass.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"debug lines: " + std::move(what)});
}

constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
constexpr VmaAllocationCreateFlags kHostWrite =
    VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

enum Resource : std::uint8_t { r_frame, r_segments, r_depth, r_count };
constexpr std::array<rhi::BindingRequest, r_count> kResources{{
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_segments", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_depth", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
}};

// debug_lines.slang LineFrame (std140).
struct DebugLineFrameGpu {
    glm::vec4 view_proj[4];
    glm::vec4 extent;
    glm::vec4 depth;
    glm::vec4 style;
};
static_assert(sizeof(DebugLineFrameGpu) == 112, "must match debug_lines.slang LineFrame");

// The first buffer holds this many segments; it grows by doubling.
constexpr std::uint32_t kInitialLines = 4096;

[[nodiscard]] float finite_or(float v, float fallback) { return std::isfinite(v) ? v : fallback; }

[[nodiscard]] DebugLineFrameGpu make_constants(const DebugLineFrame& f) {
    DebugLineFrameGpu c{};
    for (int i = 0; i < 4; ++i) c.view_proj[i] = f.view_proj[i];
    const float w = static_cast<float>(std::max(f.output_extent.width, 1U));
    const float h = static_cast<float>(std::max(f.output_extent.height, 1U));
    c.extent = glm::vec4(w, h, 1.0F / w, 1.0F / h);
    // Perspective projections have P[3][3] == 0 (w = -z_view); orthographic
    // ones keep w = 1 and a linear depth.
    const bool ortho = std::abs(f.projection[3][3]) > 0.5F;
    c.depth = glm::vec4(static_cast<float>(f.depth_extent.width),
                        static_cast<float>(f.depth_extent.height), f.projection[2][2],
                        f.projection[3][2]);
    c.style = glm::vec4(std::clamp(finite_or(f.half_width_px, 1.0F), 0.25F, 16.0F),
                        std::clamp(finite_or(f.feather_px, 1.0F), 0.0F, 4.0F),
                        std::clamp(finite_or(f.hidden_alpha, 0.3F), 0.0F, 1.0F),
                        ortho ? 1.0F : 0.0F);
    return c;
}

} // namespace

std::expected<DebugLinePass, core::Error>
DebugLinePass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                      rhi::PipelineCache& cache, const std::string& cooked_shader_dir,
                      VkFormat color_format) {
    DebugLinePass out;
    out.db_fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out.db_fns_.valid()) return fail("descriptor buffer functions unavailable");

    auto shader = cache.load(cooked_shader_dir + "/debug_lines.spv");
    if (!shader) return std::unexpected(shader.error());
    auto bindings = rhi::reflected_bindings((*shader)->reflection, kResources, kStages);
    if (!bindings) return fail(bindings.error().message);
    for (const rhi::DescriptorBinding& b : *bindings) out.slots_.push_back(b.binding);
    auto layout = rhi::DescriptorSetLayout::create(device, out.db_fns_, *bindings);
    if (!layout) return std::unexpected(layout.error());
    out.layout_ = std::move(*layout);

    const std::array<VkFormat, 1> color_formats{color_format};
    const VkDescriptorSetLayout   set_layout = out.layout_.handle();
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    info.color_formats = color_formats; // no vertex input: quads from the vertex id
    info.alpha_blend = true;
    info.cull_mode = VK_CULL_MODE_NONE;
    info.set_layouts = {&set_layout, 1};
    auto pipeline = cache.create_graphics_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    out.pipeline_ = std::move(*pipeline);

    auto constants = allocator.create_buffer(
        sizeof(DebugLineFrameGpu),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO, kHostWrite);
    if (!constants) return std::unexpected(constants.error());
    out.constants_ = std::move(*constants);
    out.constants_address_ = rhi::buffer_device_address(device.handle(), out.constants_);
    out.device_ = &device;
    out.allocator_ = &allocator;
    return out;
}

std::expected<void, core::Error> DebugLinePass::ensure_capacity(std::uint32_t lines) {
    if (lines <= capacity_) return {};
    std::uint32_t capacity = std::max(capacity_, kInitialLines);
    while (capacity < lines) capacity = std::min(capacity * 2U, k_max_lines);
    auto buffer = allocator_->create_buffer(
        static_cast<VkDeviceSize>(capacity) * sizeof(DebugLine),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO, kHostWrite);
    if (!buffer) return std::unexpected(buffer.error());
    // The previous buffer belongs to this frame slot, whose last submission
    // has completed (the slot's fence was waited on before recording).
    lines_ = std::move(*buffer);
    lines_address_ = rhi::buffer_device_address(device_->handle(), lines_);
    capacity_ = capacity;
    return {};
}

std::expected<void, core::Error>
DebugLinePass::add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle target,
                            rhi::ResourceHandle depth, std::span<const DebugLine> lines,
                            const DebugLineFrame& frame) {
    if (!valid()) return fail("pass not created");
    if (lines.empty() || frame.output_extent.width == 0 || frame.output_extent.height == 0 ||
        frame.depth_extent.width == 0 || frame.depth_extent.height == 0) {
        return {};
    }
    const auto count = static_cast<std::uint32_t>(
        std::min<std::size_t>(lines.size(), k_max_lines));
    if (auto c = ensure_capacity(count); !c) return std::unexpected(c.error());
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(count) * sizeof(DebugLine);
    std::memcpy(lines_.mapped(), lines.data(), static_cast<std::size_t>(bytes));
    if (auto f = lines_.flush(0, bytes); !f) return std::unexpected(f.error());
    const DebugLineFrameGpu constants = make_constants(frame);
    std::memcpy(constants_.mapped(), &constants, sizeof(constants));
    if (auto f = constants_.flush(0, sizeof(constants)); !f) return std::unexpected(f.error());

    auto db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, layout_);
    if (!db) return std::unexpected(db.error());
    descriptor_ = std::move(*db);

    const VkExtent2D extent = frame.output_extent;
    graph.add_pass("debug_lines", rhi::PassType::graphics)
        .reads(depth, rhi::ResourceUsage::sampled_graphics)
        .writes(target, rhi::ResourceUsage::color_attachment)
        .execute([this, target, depth, extent, count, bytes](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            const std::vector<std::uint32_t>& s = slots_;
            descriptor_.write_uniform_buffer(s[r_frame], constants_address_,
                                             sizeof(DebugLineFrameGpu));
            descriptor_.write_storage_buffer(s[r_segments], lines_address_, bytes);
            descriptor_.write_sampled_image(s[r_depth], ctx.resolve(depth).view,
                                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

            VkRenderingAttachmentInfo color{};
            color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            color.imageView = ctx.resolve(target).view;
            color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; // draw over the frame
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

            VkRenderingInfo rendering{};
            rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            rendering.renderArea = {{0, 0}, extent};
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = 1;
            rendering.pColorAttachments = &color;
            vkCmdBeginRendering(cmd, &rendering);

            VkViewport viewport{};
            viewport.width = static_cast<float>(extent.width);
            viewport.height = static_cast<float>(extent.height);
            viewport.minDepth = 0.0F;
            viewport.maxDepth = 1.0F;
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            const VkRect2D scissor{{0, 0}, extent};
            vkCmdSetScissor(cmd, 0, 1, &scissor);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
            descriptor_.bind(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.layout(), 0);
            vkCmdDraw(cmd, count * 6U, 1, 0, 0);
            vkCmdEndRendering(cmd);
        });
    return {};
}

} // namespace engine::renderer
