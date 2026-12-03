// TerrainPass pipelines (R27.2): the GBuffer pipeline (and its render.pick
// twin) and the depth-only shadow-caster pipeline, both drawing
// TerrainCdlod's patches (its `g_cdlod` ParameterBlock, in the set
// reflection gives it in each shader), and the sun-shadow caster recorded by
// ShadowPass inside each cascade (R12).

#include <array>
#include <cstddef>
#include <string>
#include <utility>

#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

// Mirrors PushConstants in terrain_shadow.slang (48 bytes).
struct TerrainShadowPush {
    VkDeviceAddress cascades = 0;
    std::uint32_t   cascade = 0;
    std::uint32_t   view = cdlod_view_shadow;
    glm::vec4       camera{0.0F}; // xyz camera world position
    std::uint32_t   bucket = 0;
    std::uint32_t   pad[3]{};
};
static_assert(sizeof(TerrainShadowPush) == 48, "must match terrain_shadow.slang PushConstants");
static_assert(offsetof(TerrainShadowPush, camera) == 16, "must match terrain_shadow.slang");

constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
constexpr std::uint32_t k_draw_push_bytes = 192; // terrain.slang PushConstants

} // namespace

std::expected<void, core::Error>
TerrainPass::create_pipelines(rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    auto shader = cache.load(cooked_shader_dir + "/terrain.spv");
    if (!shader) return std::unexpected(shader.error());
    auto set_layouts = cdlod_.pipeline_set_layouts(**shader, layout_, draw_set_);
    if (!set_layouts) return std::unexpected(set_layouts.error());

    const VkPushConstantRange pc{kStages, 0, k_draw_push_bytes};
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    info.color_formats = gbuffer_color_formats;
    info.depth_format = gbuffer_depth_format;
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL; // standard [0,1] depth
    info.cull_mode = VK_CULL_MODE_NONE;                  // patch winding is not fixed
    info.set_layouts = *set_layouts;
    info.push_constants = {&pc, 1};
    auto pipeline = cache.create_graphics_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    pipeline_ = std::move(*pipeline);
    // The pick pass's twin is created on the first pick (ensure_pick_pipeline).
    cache_ = &cache;
    terrain_shader_ = *shader;
    return {};
}

std::expected<void, core::Error> TerrainPass::prepare_pick() {
    if (pick_pipeline_.handle() != VK_NULL_HANDLE) return {};
    if (cache_ == nullptr || terrain_shader_ == nullptr) {
        return std::unexpected(core::Error{"terrain pass: not created"});
    }
    // The same state as the GBuffer pipeline (create_pipelines), into the
    // pick targets with pick_main.
    std::uint32_t draw_set = 0;
    auto set_layouts = cdlod_.pipeline_set_layouts(*terrain_shader_, layout_, draw_set);
    if (!set_layouts) return std::unexpected(set_layouts.error());
    if (draw_set != draw_set_) {
        return std::unexpected(core::Error{"terrain pass: pick and GBuffer sets differ"});
    }
    const VkPushConstantRange pc{kStages, 0, k_draw_push_bytes};
    static constexpr std::array<VkFormat, 2> k_pick_formats{pick_id_format, pick_normal_format};
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = terrain_shader_;
    info.fragment = terrain_shader_;
    info.fragment_entry = "pick_main";
    info.color_formats = k_pick_formats;
    info.depth_format = pick_depth_format;
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.cull_mode = VK_CULL_MODE_NONE;
    info.set_layouts = *set_layouts;
    info.push_constants = {&pc, 1};
    auto pick = cache_->create_graphics_pipeline(info);
    if (!pick) return std::unexpected(pick.error());
    pick_pipeline_ = std::move(*pick);
    return {};
}

std::expected<void, core::Error>
TerrainPass::create_shadow_pipeline(rhi::PipelineCache& cache,
                                    const std::string& cooked_shader_dir) {
    auto shader = cache.load(cooked_shader_dir + "/terrain_shadow.spv");
    if (!shader) return std::unexpected(shader.error());
    // The shadow shader has no globals of its own: its CDLOD block is set 0.
    auto set_layouts = cdlod_.pipeline_set_layouts(**shader, layout_, shadow_draw_set_);
    if (!set_layouts) return std::unexpected(set_layouts.error());
    const VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(TerrainShadowPush)};
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    // Same format and pancaking as the ShadowPass map (both follow the device).
    info.depth_format = shadow_map_format(*device_);
    info.depth_clamp = shadow_pancaking(*device_);
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.cull_mode = VK_CULL_MODE_NONE;
    info.set_layouts = *set_layouts;
    info.push_constants = {&pc, 1};
    auto pipeline = cache.create_graphics_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    shadow_pipeline_ = std::move(*pipeline);
    return {};
}

ShadowCaster TerrainPass::shadow_casters(const glm::mat4& /*cull_view_proj*/,
                                         const glm::vec3& camera_pos,
                                         const glm::vec3& /*anchor*/) {
    if (!shadow_selected_) return {};
    ShadowCaster out;
    out.record = [this, camera_pos](VkCommandBuffer cmd, std::uint32_t cascade,
                                    VkDeviceAddress cascades) {
        record_shadow(cmd, cascade, cascades, camera_pos);
    };
    // The cascades draw this frame's selection: after terrain_lod_select,
    // with its writes visible to the indirect and vertex reads.
    const TerrainCdlod::Outputs sel = cdlod_.outputs();
    out.reads = {{sel.draws, rhi::ResourceUsage::buffer_read_indirect},
                 {sel.patches, rhi::ResourceUsage::buffer_read_vertex},
                 {sel.offsets, rhi::ResourceUsage::buffer_read_vertex}};
    return out;
}

void TerrainPass::record_shadow(VkCommandBuffer cmd, std::uint32_t cascade,
                                VkDeviceAddress cascades, const glm::vec3& camera) const {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_pipeline_.handle());
    // The shadow shader reads no tile resource: only the CDLOD block (when
    // reflection placed it in set 1, the far bucket's set fills set 0).
    cdlod_.bind(cmd, shadow_pipeline_.layout(), shadow_draw_set_, &far_descriptor_);
    for (const auto& [bucket, set] : buckets_) {
        TerrainShadowPush push{};
        push.cascades = cascades;
        push.cascade = cascade;
        push.camera = glm::vec4(camera, 0.0F);
        push.bucket = bucket;
        vkCmdPushConstants(cmd, shadow_pipeline_.layout(), VK_SHADER_STAGE_VERTEX_BIT, 0,
                           sizeof(push), &push);
        cdlod_.draw(cmd, cdlod_view_shadow, bucket);
    }
}

} // namespace engine::renderer
