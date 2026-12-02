// TerrainPass pipelines (R27.2): the GBuffer pipeline (and its render.pick
// twin) and the depth-only
// shadow-caster pipeline, both drawing TerrainCdlod's patches (set 1), and
// the sun-shadow caster recorded by ShadowPass inside each cascade (R12).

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

// Set 1 as lib/terrain_cdlod_draw.slang declares it; checked against the
// shaders' reflection so a shader edit cannot silently move a slot.
constexpr std::array<rhi::BindingRequest, 4> kCdlodResources{{
    {"g_cdlod_frame", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cdlod_pages", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_cdlod_patches", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cdlod_offsets", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

[[nodiscard]] std::expected<void, core::Error> check_set1(const rhi::LoadedShader& shader,
                                                          const char* name) {
    for (std::size_t i = 0; i < kCdlodResources.size(); ++i) {
        const rhi::BindingRequest& want = kCdlodResources[i];
        const rhi::DescriptorBinding* b = shader.reflection.find_binding(want.name);
        if (b == nullptr) continue; // stripped (unused by this shader)
        if (b->set != 1 || b->binding != i || b->type != want.type) {
            return std::unexpected(core::Error{
                std::string(name) + ": lib/terrain_cdlod_draw.slang must bind '" +
                std::string(want.name) + "' at set 1, slot " + std::to_string(i)});
        }
    }
    return {};
}

} // namespace

std::expected<void, core::Error>
TerrainPass::create_pipelines(rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    auto shader = cache.load(cooked_shader_dir + "/terrain.spv");
    if (!shader) return std::unexpected(shader.error());
    if (auto ok = check_set1(**shader, "terrain"); !ok) return ok;

    const VkPushConstantRange pc{kStages, 0, k_draw_push_bytes};
    const std::array<VkDescriptorSetLayout, 2> set_layouts{layout_.handle(),
                                                           cdlod_.draw_layout().handle()};
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    info.color_formats = gbuffer_color_formats;
    info.depth_format = gbuffer_depth_format;
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL; // standard [0,1] depth
    info.cull_mode = VK_CULL_MODE_NONE;                  // patch winding is not fixed
    info.set_layouts = set_layouts;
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
    const VkPushConstantRange pc{kStages, 0, k_draw_push_bytes};
    const std::array<VkDescriptorSetLayout, 2> set_layouts{layout_.handle(),
                                                           cdlod_.draw_layout().handle()};
    static constexpr std::array<VkFormat, 2> k_pick_formats{pick_id_format, pick_normal_format};
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = terrain_shader_;
    info.fragment = terrain_shader_;
    info.fragment_entry = "pick_main";
    info.color_formats = k_pick_formats;
    info.depth_format = pick_depth_format;
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.cull_mode = VK_CULL_MODE_NONE;
    info.set_layouts = set_layouts;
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
    if (auto ok = check_set1(**shader, "terrain shadow"); !ok) return ok;
    const VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(TerrainShadowPush)};
    const std::array<VkDescriptorSetLayout, 2> set_layouts{layout_.handle(),
                                                           cdlod_.draw_layout().handle()};
    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    // Same format and pancaking as the ShadowPass map (both follow the device).
    info.depth_format = shadow_map_format(*device_);
    info.depth_clamp = shadow_pancaking(*device_);
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.cull_mode = VK_CULL_MODE_NONE;
    info.set_layouts = set_layouts;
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
    // The shadow shader reads no set-0 resource, but the layout has the slot.
    cdlod_.bind(cmd, shadow_pipeline_.layout(), far_descriptor_);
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
