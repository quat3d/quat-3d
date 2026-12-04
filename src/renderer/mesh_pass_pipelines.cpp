// The GBuffer / pick pipelines of the mesh pass and the descriptor layout they
// share: split out of mesh_pass.cpp, which records the frame.

#include "mesh_pass_internal.hpp"

#include <array>
#include <cstddef>

#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer::mesh_pass_detail {

namespace {

constexpr VkShaderStageFlags kMaterialStages = VK_SHADER_STAGE_FRAGMENT_BIT;

// Fragment entry point of each alpha mode in a GBuffer program, of its
// LOD-crossfade twin (R9.4.2) and of its relief twin (R28; opaque and
// alpha-tested only).
[[nodiscard]] const char* fragment_entry(GBufferAlphaMode alpha, bool dithered,
                                         bool parallax = false) {
    if (parallax) {
        if (alpha == GBufferAlphaMode::masked) {
            return dithered ? "fragment_masked_parallax_dithered" : "fragment_masked_parallax";
        }
        return dithered ? "fragment_parallax_dithered" : "fragment_parallax";
    }
    switch (alpha) {
    case GBufferAlphaMode::masked:
        return dithered ? "fragment_masked_dithered" : "fragment_masked";
    case GBufferAlphaMode::seasonal:
        return dithered ? "fragment_seasonal_dithered" : "fragment_seasonal";
    case GBufferAlphaMode::opaque: break;
    }
    return dithered ? "fragment_dithered" : "fragment_main";
}

// The pick pass's twin of each (render.pick, lib/pick.slang).
[[nodiscard]] const char* pick_entry(GBufferAlphaMode alpha, bool dithered) {
    switch (alpha) {
    case GBufferAlphaMode::masked: return dithered ? "pick_masked_dithered" : "pick_masked";
    case GBufferAlphaMode::seasonal: return dithered ? "pick_seasonal_dithered" : "pick_seasonal";
    case GBufferAlphaMode::opaque: break;
    }
    return dithered ? "pick_dithered" : "pick_main";
}

// The vertex entry point whose outputs are exactly what that variant's
// fragment entry point reads (gbuffer.slang VsOut<X, P>): a vertex output
// nothing consumes is a validation warning (#512), so each alpha mode that
// reads the object-space position or the instance hash has its own, and the
// pick twins add the instance id. The relief twins read what their alpha
// mode reads (seasonal materials draw flat). An authored material program
// has only vertex_main and vertex_pick, its alpha cut-out reading no varying.
[[nodiscard]] const char* vertex_entry(GBufferAlphaMode alpha, bool pick) {
    switch (alpha) {
    case GBufferAlphaMode::masked: return pick ? "vertex_pick_masked" : "vertex_masked";
    case GBufferAlphaMode::seasonal: return pick ? "vertex_pick_seasonal" : "vertex_seasonal";
    case GBufferAlphaMode::opaque: break;
    }
    return pick ? "vertex_pick" : "vertex_main";
}

} // namespace

// Material descriptor set 0, matching PbrMaterial in material.slang (verified
// against the gbuffer.slang SPIR-V): uniform params at 0, the five optional
// textures as sampled images at 1..5, the shared sampler at 6 and the
// parallax height map at 7 (R28).
std::array<rhi::DescriptorBinding, 8> material_bindings() {
    using rhi::DescriptorBinding;
    return {{
        {0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kMaterialStages},
        {0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kMaterialStages},
        {0, 2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kMaterialStages},
        {0, 3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kMaterialStages},
        {0, 4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kMaterialStages},
        {0, 5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kMaterialStages},
        {0, 6, VK_DESCRIPTOR_TYPE_SAMPLER, 1, kMaterialStages},
        {0, 7, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, kMaterialStages},
    }};
}

[[nodiscard]] std::expected<rhi::ManagedPipeline, core::Error>
create_gbuffer_pipeline(rhi::PipelineCache& cache, const rhi::LoadedShader& program,
                        VkDescriptorSetLayout set_layout,
                        GBufferAlphaMode alpha, bool dithered, bool parallax, bool pick) {
    // Vertex input mirrors asset::Vertex.
    const VkVertexInputBindingDescription vbind{0, sizeof(asset::Vertex),
                                                VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 4> vattrs{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(asset::Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(asset::Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(asset::Vertex, uv)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(asset::Vertex, tangent)},
    }};
    const VkPushConstantRange pc{k_push_stages, 0, sizeof(GBufferPushConstants)};

    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = &program;
    info.fragment = &program;
    info.vertex_entry = vertex_entry(alpha, pick);
    static constexpr std::array<VkFormat, 2> k_pick_formats{pick_id_format, pick_normal_format};
    info.fragment_entry = pick ? pick_entry(alpha, dithered) : fragment_entry(alpha, dithered, parallax);
    // Every GBuffer variant writes every GBuffer target; the pick twins the
    // pick targets (pick_pass.hpp).
    info.color_formats = pick ? std::span<const VkFormat>(k_pick_formats)
                              : std::span<const VkFormat>(gbuffer_color_formats);
    info.depth_format = pick ? pick_depth_format : gbuffer_depth_format;
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL; // standard [0,1] depth
    info.cull_mode = VK_CULL_MODE_NONE;                  // double-sided for now
    info.vertex_bindings = {&vbind, 1};
    info.vertex_attributes = vattrs;
    info.set_layouts = {&set_layout, 1};
    info.push_constants = {&pc, 1};
    return cache.create_graphics_pipeline(info);
}

} // namespace engine::renderer::mesh_pass_detail
