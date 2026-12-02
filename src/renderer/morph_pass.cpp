#include "engine/renderer/morph_pass.hpp"

#include <array>
#include <string>
#include <utility>

#include "engine/asset/mesh_types.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

constexpr VkShaderStageFlags kComputeStage = VK_SHADER_STAGE_COMPUTE_BIT;

// Mirrors PushConstants in morph.slang.
struct MorphPushConstants {
    std::uint32_t vertex_count = 0;
    std::uint32_t target_count = 0;
    std::uint32_t write_previous = 0;
    std::uint32_t delta_count = 0;
};

// morph.slang's resources, by name; their binding slots come from the
// shader's reflection, in this order.
enum Resource : std::uint8_t {
    r_vertices_in,
    r_offsets,
    r_deltas,
    r_weights,
    r_prev_weights,
    r_vertices_out,
    r_prev_positions,
    r_count
};
constexpr std::array<rhi::BindingRequest, r_count> kResources{{
    {"g_vertices_in", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_offsets", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_deltas", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_weights", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_prev_weights", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_vertices_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_prev_positions", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

constexpr VkDeviceSize kVertexSize = 48; // asset::Vertex, as morph.slang reads it
constexpr VkDeviceSize kPreviousSize = 16;
static_assert(sizeof(asset::Vertex) == kVertexSize, "morph.slang reads 48-byte vertices");

} // namespace

std::expected<MorphPass, core::Error>
MorphPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                  rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    MorphPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;

    out.db_fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out.db_fns_.valid()) return fail("morph pass: descriptor buffer functions unavailable");

    auto shader = cache.load(cooked_shader_dir + "/morph.spv");
    if (!shader) return std::unexpected(shader.error());
    auto bindings = rhi::reflected_bindings((*shader)->reflection, kResources, kComputeStage);
    if (!bindings) return fail("morph pass: " + bindings.error().message);
    for (const rhi::DescriptorBinding& b : *bindings) out.slots_.push_back(b.binding);
    auto layout = rhi::DescriptorSetLayout::create(device, out.db_fns_, *bindings);
    if (!layout) return std::unexpected(layout.error());
    out.layout_ = std::move(*layout);

    const VkDescriptorSetLayout set_layout = out.layout_.handle();
    const VkPushConstantRange pc{kComputeStage, 0, sizeof(MorphPushConstants)};
    rhi::ComputePipeline::CreateInfo info{};
    info.shader = *shader;
    info.set_layouts = {&set_layout, 1};
    info.push_constants = {&pc, 1};
    auto pipeline = cache.create_compute_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    out.pipeline_ = std::move(*pipeline);
    return out;
}

std::expected<void, core::Error>
MorphPass::record(VkCommandBuffer cmd, std::span<const MorphDispatch> dispatches) {
    frame_descriptors_.clear();
    if (dispatches.empty()) return {};
    frame_descriptors_.reserve(dispatches.size());
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_.handle());

    for (const MorphDispatch& d : dispatches) {
        const VkDeviceSize vertices = d.vertex_count;
        const VkDeviceSize targets = d.weights_size / sizeof(float);
        const VkDeviceSize deltas = d.deltas_size / sizeof(asset::MorphDelta);
        if (vertices == 0 || targets == 0 || deltas == 0) continue;
        // The shader indexes by vertex and trusts these sizes.
        if (d.vertices_in_size < vertices * kVertexSize || d.vertices_out_size < vertices * kVertexSize ||
            d.offsets_size < (vertices + 1) * sizeof(std::uint32_t)) {
            return fail("morph pass: a buffer is smaller than the vertex count");
        }
        const bool previous = d.prev_positions_out != 0;
        if (previous && d.prev_positions_out_size < vertices * kPreviousSize) {
            return fail("morph pass: previous-position buffer smaller than the vertex count");
        }
        auto db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, layout_);
        if (!db) return std::unexpected(db.error());
        db->write_storage_buffer(slots_[r_vertices_in], d.vertices_in, d.vertices_in_size);
        db->write_storage_buffer(slots_[r_offsets], d.offsets, d.offsets_size);
        db->write_storage_buffer(slots_[r_deltas], d.deltas, d.deltas_size);
        db->write_storage_buffer(slots_[r_weights], d.weights, d.weights_size);
        // Without previous data the shader never reads these slots; they
        // still need valid descriptors, so they alias the current buffers.
        db->write_storage_buffer(slots_[r_prev_weights],
                                 d.prev_weights != 0 ? d.prev_weights : d.weights, d.weights_size);
        db->write_storage_buffer(slots_[r_vertices_out], d.vertices_out, d.vertices_out_size);
        db->write_storage_buffer(slots_[r_prev_positions],
                                 previous ? d.prev_positions_out : d.vertices_out,
                                 previous ? d.prev_positions_out_size : d.vertices_out_size);
        frame_descriptors_.push_back(std::move(*db));

        frame_descriptors_.back().bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_.layout(), 0);
        const MorphPushConstants push{d.vertex_count, static_cast<std::uint32_t>(targets),
                                      previous ? 1U : 0U, static_cast<std::uint32_t>(deltas)};
        vkCmdPushConstants(cmd, pipeline_.layout(), kComputeStage, 0, sizeof(push), &push);
        vkCmdDispatch(cmd, (d.vertex_count + 63) / 64, 1, 1);
    }

    // The skinning pass reads the morphed vertices (and previous positions)
    // as storage buffers; unskinned draws fetch them as vertices and read the
    // previous positions by device address in the vertex shader.
    VkMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                           VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT |
                           VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                            VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
    return {};
}

} // namespace engine::renderer
