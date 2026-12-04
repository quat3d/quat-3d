#include "engine/renderer/transparent_pass.hpp"

#include <algorithm>
#include <cmath>
#include <array>
#include <bit>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "csm_binding.hpp"
#include "forward_decal_binding.hpp"
#include "gi_binding.hpp"
#include "media_binding.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

constexpr VkShaderStageFlags kMaterialStages = VK_SHADER_STAGE_FRAGMENT_BIT;

// transparent.slang's resources, bound by name (slots from its reflection,
// CLAUDE.md): the material (uniform params, five textures, sampler), the
// scene-colour mip chain + its sampler (glass transmission), the IBL maps
// (environment reflection on glass), the volume thickness texture, the
// clustered lights, the frame's participating media (R27.4) and the radiance
// cache (R15.2: constants, irradiance, visibility and probe-data images;
// lib/gi_lookup.slang's gi_surface). The media's IBL cube is the one the
// volumetrics lit the fog with, so it is a binding of its own: the glass's
// IBL is this call's `ibl`, whatever the media hold.
// #487: the sun's cascaded shadow map (g_shadow_map, g_shadow_transmittance, the
// comparison and point samplers, g_cascades: lib/csm.slang's csm_sun_visibility).
// R24.2: the clustered decals' g_fdecal block (lib/forward_decal_set.slang)
// is the pipeline layout's set 1, after these; forward_decal_layout checks
// the shader puts it there and takes its slots from reflection too.
constexpr std::uint32_t kDecalSet = 1;
// `Slot` indexes slots_.
enum Slot : std::size_t {
    s_params, s_base_color, s_normal, s_metallic_roughness, s_emissive, s_occlusion, s_samp,
    s_scene_color, s_scene_sampler, s_irradiance, s_prefiltered, s_brdf_lut, s_ibl_sampler,
    s_thickness, s_cluster_params, s_lights, s_cluster_grid, s_cluster_indices, s_media,
    s_media_ap, s_media_fog, s_media_transmittance, s_media_irradiance, s_gi_volume,
    s_gi_irradiance, s_gi_visibility, s_gi_probe_data, s_shadow_map, s_shadow_transmittance,
    s_shadow_cmp, s_shadow_point, s_cascades, s_count
};
constexpr std::array<rhi::BindingRequest, s_count> kResources{{
    {"g_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_base_color", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_normal", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_metallic_roughness", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_emissive", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_occlusion", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_samp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_scene_color", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_scene_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_prefiltered", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_brdf_lut", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_ibl_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_thickness", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_cluster_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_lights", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cluster_grid", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cluster_indices", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_media", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_media_ap", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_media_fog", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_media_transmittance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_media_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_gi_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_gi_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_gi_visibility", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_gi_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_shadow_map", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_shadow_transmittance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_shadow_cmp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_shadow_point", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_cascades", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

// Where transparent.slang takes the media (MediaBinding writes them).
[[nodiscard]] detail::MediaSlots
media_slots_of(const std::array<std::uint32_t, s_count>& sl) {
    return {sl[s_media], sl[s_media_ap], sl[s_media_fog], sl[s_media_transmittance],
            sl[s_media_irradiance]};
}

// Where transparent.slang takes the sun's shadows (CsmBinding writes them).
[[nodiscard]] detail::CsmSlots csm_slots_of(const std::array<std::uint32_t, s_count>& sl) {
    return {sl[s_shadow_map], sl[s_shadow_transmittance], sl[s_shadow_cmp], sl[s_shadow_point],
            sl[s_cascades]};
}

// Where transparent.slang takes the radiance cache (GiBinding writes it).
[[nodiscard]] detail::GiSlots gi_slots_of(const std::array<std::uint32_t, s_count>& sl) {
    return {sl[s_gi_volume], sl[s_gi_irradiance], sl[s_gi_visibility], sl[s_gi_probe_data],
            detail::k_gi_unbound};
}

// A single-mip, single-layer sync2 image barrier (colour aspect).
[[nodiscard]] VkImageMemoryBarrier2
mip_barrier(VkImage image, std::uint32_t mip, VkImageLayout old_layout, VkImageLayout new_layout,
            VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
            VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) {
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask = src_stage;
    b.srcAccessMask = src_access;
    b.dstStageMask = dst_stage;
    b.dstAccessMask = dst_access;
    b.oldLayout = old_layout;
    b.newLayout = new_layout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, 0, 1};
    return b;
}

void submit_barriers(VkCommandBuffer cmd, std::span<const VkImageMemoryBarrier2> barriers) {
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = static_cast<std::uint32_t>(barriers.size());
    dep.pImageMemoryBarriers = barriers.data();
    vkCmdPipelineBarrier2(cmd, &dep);
}

} // namespace

std::expected<TransparentPass, core::Error>
TransparentPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                        rhi::PipelineCache& cache, const rhi::TransferContext& transfer,
                        const std::string& cooked_shader_dir) {
    TransparentPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;

    out.db_fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out.db_fns_.valid()) {
        return fail("transparent pass: descriptor buffer functions unavailable");
    }

    auto media = detail::MediaBinding::create(device, allocator);
    if (!media) return std::unexpected(media.error());
    out.media_ = std::move(*media);
    auto gi = detail::GiBinding::create(device, allocator);
    if (!gi) return std::unexpected(gi.error());
    out.gi_ = std::move(*gi);
    auto csm = detail::CsmBinding::create(device, allocator);
    if (!csm) return std::unexpected(csm.error());
    out.csm_ = std::move(*csm);

    // R24.2: the decal variant indexes the decal textures per fragment
    // (NonUniformResourceIndex); without that feature the pass draws without
    // decals rather than not at all.
    const bool decals = device.non_uniform_image_indexing();
    auto shader = cache.load(cooked_shader_dir +
                             (decals ? "/transparent_decals.spv" : "/transparent.spv"));
    if (!shader) return std::unexpected(shader.error());
    auto bindings = rhi::reflected_bindings((*shader)->reflection, kResources, kMaterialStages);
    if (!bindings) return fail("transparent pass: " + bindings.error().message);
    static_assert(std::tuple_size_v<decltype(out.slots_)> == s_count);
    for (std::size_t i = 0; i < s_count; ++i) out.slots_[i] = (*bindings)[i].binding;
    auto layout = rhi::DescriptorSetLayout::create(device, out.db_fns_, *bindings);
    if (!layout) return std::unexpected(layout.error());
    out.material_layout_ = std::move(*layout);
    if (decals) {
        auto binding = detail::ForwardDecalBinding::create(device, allocator, (*shader)->reflection,
                                                           kMaterialStages, kDecalSet);
        if (!binding) return fail("transparent pass: " + binding.error().message);
        out.decals_ = std::move(*binding);
    }

    const VkVertexInputBindingDescription vbind{0, sizeof(asset::Vertex),
                                                VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 4> vattrs{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(asset::Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(asset::Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(asset::Vertex, uv)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(asset::Vertex, tangent)},
    }};
    const std::array<VkFormat, 1> color_formats{hdr_color_format};
    const VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                 sizeof(TransparentPushConstants)};
    const std::array<VkDescriptorSetLayout, 2> set_layouts{
        out.material_layout_.handle(), decals ? out.decals_->layout() : VK_NULL_HANDLE};

    rhi::GraphicsPipeline::CreateInfo info{};
    info.vertex = *shader;
    info.fragment = *shader;
    info.color_formats = color_formats;
    info.depth_format = gbuffer_depth_format;
    info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.vertex_bindings = {&vbind, 1};
    info.vertex_attributes = vattrs;
    info.set_layouts = {set_layouts.data(), decals ? 2U : 1U};
    info.push_constants = {&pc, 1};

    // Blend pipeline: glTF BLEND. Read-only depth, two-sided, SRC_ALPHA blend.
    info.depth_write = false;
    info.alpha_blend = true;
    info.cull_mode = VK_CULL_MODE_NONE;
    auto blend = cache.create_graphics_pipeline(info);
    if (!blend) return std::unexpected(blend.error());
    out.blend_pipeline_ = std::move(*blend);

    // Transmission pipeline: glTF KHR_materials_transmission is NOT alpha
    // blending — glass writes depth, replaces the pixel (the shader composites
    // the refracted background itself) and is back-face culled unless the
    // material is doubleSided (cull mode is dynamic, set per draw).
    info.depth_write = true;
    info.alpha_blend = false;
    info.dynamic_cull_mode = true;
    auto transmission = cache.create_graphics_pipeline(info);
    if (!transmission) return std::unexpected(transmission.error());
    out.transmission_pipeline_ = std::move(*transmission);

    auto sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::repeat,
                                       material_sampler_max_lod);
    if (!sampler) return std::unexpected(sampler.error());
    out.sampler_ = std::move(*sampler);

    auto scene_sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::clamp_to_edge,
                                             kSceneColorMips);
    if (!scene_sampler) return std::unexpected(scene_sampler.error());
    out.scene_sampler_ = std::move(*scene_sampler);

    const std::array<std::uint8_t, 4> white{255, 255, 255, 255};
    auto img = rhi::upload_device_image(allocator, transfer, white.data(), white.size(),
                                        VkExtent2D{1, 1}, VK_FORMAT_R8G8B8A8_UNORM);
    if (!img) return std::unexpected(img.error());
    auto view = rhi::create_image_view(device.handle(), img->handle(), VK_FORMAT_R8G8B8A8_UNORM);
    if (!view) return std::unexpected(view.error());
    out.fallback_texture_.image = std::move(*img);
    out.fallback_texture_.view = std::move(*view);
    out.fallback_texture_.format = VK_FORMAT_R8G8B8A8_UNORM;

    auto mat = asset::upload_material(asset::PbrMaterialParams{}, asset::MaterialTextures{},
                                      allocator, transfer);
    if (!mat) return std::unexpected(mat.error());
    out.default_material_ = std::move(*mat);

    auto fallback_ibl = IblMaps::create_fallback(device, allocator);
    if (!fallback_ibl) return std::unexpected(fallback_ibl.error());
    out.fallback_ibl_ = std::move(*fallback_ibl);

    auto empty = EmptyLightClusters::create(device, allocator);
    if (!empty) return std::unexpected(empty.error());
    out.empty_lights_ = std::move(*empty);

    return out;
}

VkImageView TransparentPass::texture_view_or_fallback(
    const asset::AssetHandle<asset::TextureAsset>& handle) const {
    if (handle.valid() && handle.is_loaded() && handle->valid()) {
        return handle->view.handle();
    }
    return fallback_texture_.view.handle();
}

std::expected<void, core::Error> TransparentPass::ensure_scene_color(VkExtent2D extent) {
    if (scene_color_.handle() != VK_NULL_HANDLE && scene_color_extent_.width == extent.width &&
        scene_color_extent_.height == extent.height) {
        return {};
    }
    const std::uint32_t full_chain =
        static_cast<std::uint32_t>(std::bit_width(std::max(extent.width, extent.height)));
    const std::uint32_t mips = std::min(kSceneColorMips, full_chain);

    auto image = allocator_->create_image(hdr_color_format, extent,
                                          VK_IMAGE_USAGE_SAMPLED_BIT |
                                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                              VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                          mips);
    if (!image) return std::unexpected(image.error());
    auto view = rhi::create_image_view(device_->handle(), image->handle(), hdr_color_format,
                                       VK_IMAGE_ASPECT_COLOR_BIT, mips);
    if (!view) return std::unexpected(view.error());

    scene_color_ = std::move(*image);
    scene_color_view_ = std::move(*view);
    scene_color_extent_ = extent;
    scene_color_mips_ = mips;
    return {};
}

void TransparentPass::set_pre_exposure(float pre_exposure) {
    pre_exposure_ = std::isfinite(pre_exposure) && pre_exposure > 0.0F ? pre_exposure : 1.0F;
}

std::expected<void, core::Error> TransparentPass::set_texture_lod_bias(float bias) {
    if (bias == lod_bias_ && sampler_.handle() != VK_NULL_HANDLE) return {};
    // The slot's previous frame has finished and the material descriptors are
    // rebuilt every add_to_graph, so the old sampler can go now.
    auto sampler = rhi::create_sampler(device_->handle(), rhi::SamplerAddress::repeat,
                                       material_sampler_max_lod, 0.0F, bias);
    if (!sampler) return std::unexpected(sampler.error());
    sampler_ = std::move(*sampler);
    lod_bias_ = bias;
    return {};
}

std::expected<void, core::Error>
TransparentPass::add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle hdr,
                              rhi::ResourceHandle depth, VkExtent2D extent,
                              const glm::mat4& view_proj, const DirectionalLightParams& light,
                              const glm::vec3& camera_pos, std::span<const DrawItem> draws,
                              IblViewSet ibl, const ClusteredLights& lights,
                              float ibl_intensity, const FrameMedia& media,
                              const RadianceCacheView& gi, const ClusteredDecals& decals,
                              const ForwardSunShadows& sun) {
    return add_to_graph(graph, hdr, depth, extent, view_proj, light, camera_pos,
                        unbatched_draws(draws), ibl, lights, ibl_intensity, media, gi, decals, sun);
}

std::expected<void, core::Error>
TransparentPass::add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle hdr,
                              rhi::ResourceHandle depth, VkExtent2D extent,
                              const glm::mat4& view_proj, const DirectionalLightParams& light,
                              const glm::vec3& camera_pos, const InstancedDrawList& list,
                              IblViewSet ibl, const ClusteredLights& lights,
                              float ibl_intensity, const FrameMedia& media,
                              const RadianceCacheView& gi, const ClusteredDecals& decals,
                              const ForwardSunShadows& sun) {
    frame_descriptors_.clear();
    frame_draws_.clear();

    if (auto r = ensure_scene_color(extent); !r) return r;

    // Single-sided materials cull back faces; a mirrored instance's outside
    // faces wind the other way, so each draw's mirrored instances are drawn
    // as a separate range that culls front faces instead. Only a list that
    // has mirrored instances is partitioned (into persistent scratch); the
    // usual list is drawn as given, without a copy.
    const bool any_mirrored = std::ranges::any_of(list.instances, is_mirrored);
    if (any_mirrored) {
        mirrored_split_.draws.assign(list.draws.begin(), list.draws.end());
        mirrored_split_.instances.assign(list.instances.begin(), list.instances.end());
        mirrored_split_.motion.assign(list.motion.begin(), list.motion.end());
        unmirrored_ = partition_mirrored(mirrored_split_);
    } else {
        unmirrored_.clear();
        for (const InstancedDraw& d : list.draws) unmirrored_.push_back(d.instance_count);
    }
    const InstancedDrawList& split = any_mirrored ? mirrored_split_ : list;
    const std::vector<std::uint32_t>& unmirrored = unmirrored_;
    auto instances = instances_.upload(*device_, *allocator_, split.instances);
    if (!instances) return std::unexpected(instances.error());

    // Non-owning view set; falls back to the member black maps when empty.
    const IblViewSet maps = ibl.valid() ? ibl : fallback_ibl_.views();
    const ClusteredLightBuffers cluster_buffers =
        lights.valid() ? lights.buffers : empty_lights_.buffers();

    bool any_transmissive = false;
    for (std::size_t di = 0; di < split.draws.size(); ++di) {
        const InstancedDraw& d = split.draws[di];
        if (d.mesh == nullptr || !d.mesh->valid() || d.instance_count == 0) continue;
        if (static_cast<std::size_t>(d.first_instance) + d.instance_count >
            split.instances.size()) {
            return fail("transparent pass: draw instance range exceeds the instance array");
        }
        const asset::MaterialAsset& mat =
            (d.material != nullptr && d.material->valid()) ? *d.material : default_material_;

        auto db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, material_layout_);
        if (!db) return std::unexpected(db.error());
        const auto& sl = slots_;
        db->write_uniform_buffer(sl[s_params], mat.param_address,
                                 sizeof(asset::PbrMaterialParams));
        constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        const asset::MaterialTextures& tex = mat.textures;
        db->write_sampled_image(sl[s_base_color], texture_view_or_fallback(tex.base_color), ro);
        db->write_sampled_image(sl[s_normal], texture_view_or_fallback(tex.normal), ro);
        db->write_sampled_image(sl[s_metallic_roughness],
                                texture_view_or_fallback(tex.metallic_roughness), ro);
        db->write_sampled_image(sl[s_emissive], texture_view_or_fallback(tex.emissive), ro);
        db->write_sampled_image(sl[s_occlusion], texture_view_or_fallback(tex.occlusion), ro);
        db->write_sampler(sl[s_samp], sampler_.handle());
        db->write_sampled_image(sl[s_scene_color], scene_color_view_.handle(), ro);
        db->write_sampler(sl[s_scene_sampler], scene_sampler_.handle());
        db->write_sampled_image(sl[s_irradiance], maps.irradiance, ro);
        db->write_sampled_image(sl[s_prefiltered], maps.prefiltered, ro);
        db->write_sampled_image(sl[s_brdf_lut], maps.brdf_lut, ro);
        db->write_sampler(sl[s_ibl_sampler], maps.sampler);
        db->write_sampled_image(sl[s_thickness], texture_view_or_fallback(tex.thickness), ro);
        write_clustered_light_descriptors(*db,
                                          {sl[s_cluster_params], sl[s_lights], sl[s_cluster_grid],
                                           sl[s_cluster_indices]},
                                          cluster_buffers);

        FrameDraw fd;
        fd.vertex_buffer = d.skinned_vertices != VK_NULL_HANDLE ? d.skinned_vertices
                                                                : d.mesh->vertex_buffer.handle();
        fd.index_buffer = d.mesh->index_buffer.handle();
        fd.submeshes = d.mesh->submeshes;
        fd.first_instance = d.first_instance;
        fd.instance_count = d.instance_count;
        fd.descriptor_index = static_cast<std::uint32_t>(frame_descriptors_.size());
        fd.transmissive = (mat.params.flags & asset::material_transmission) != 0;
        const bool double_sided = (mat.params.flags & asset::material_double_sided) != 0;
        any_transmissive = any_transmissive || fd.transmissive;
        frame_descriptors_.push_back(std::move(*db));
        // The draw's unmirrored range, then its mirrored range.
        const std::uint32_t ranges[2][2] = {
            {d.first_instance, unmirrored[di]},
            {d.first_instance + unmirrored[di], d.instance_count - unmirrored[di]}};
        for (int mirrored = 0; mirrored < 2; ++mirrored) {
            if (ranges[mirrored][1] == 0) continue;
            fd.first_instance = ranges[mirrored][0];
            fd.instance_count = ranges[mirrored][1];
            fd.cull_mode = transparent_cull_mode(double_sided, mirrored != 0);
            frame_draws_.push_back(fd);
        }
    }

    // The media in front of what this pass draws (R27.4): the same aerial
    // perspective and fog the composite gave the opaque image behind it.
    detail::MediaBinding::Frame media_frame{};
    const bool with_media = !frame_draws_.empty();
    if (with_media) {
        auto mf = media_->prepare(graph, media, extent);
        if (!mf) return std::unexpected(mf.error());
        media_frame = *mf;
        for (rhi::DescriptorBuffer& d : frame_descriptors_) {
            media_->write_static(d, media_slots_of(slots_), media_frame);
        }
    }

    // R24.2: the clustered decals (set 1), or stand-ins that are never read.
    // They share the lights' froxels, so they need the lights' clusters.
    const bool with_decals = applies_decals() && decals.valid() && lights.valid();
    if (applies_decals() && !frame_draws_.empty()) {
        const ClusteredLightBuffers& stand_in = empty_lights_.buffers();
        decals_->write(with_decals ? decals : ClusteredDecals{}, stand_in.grid,
                       stand_in.grid_size, fallback_texture_.view.handle(), sampler_.handle());
    }

    TransparentPushConstants push{};
    push.view_proj = view_proj;
    push.instances = *instances;
    push.decal_count = with_decals ? decals.count : 0U;
    push.camera_pos = glm::vec4(camera_pos, std::max(ibl_intensity, 0.0F)); // w: IBL scale
    // light_direction.w: the HDR pre-exposure (R22.2.1). The media's screen
    // uv comes from MediaFrame.viewport (R27.4), not from the push constants.
    push.light_direction = glm::vec4(glm::vec3(light.direction), pre_exposure_);
    push.light_color = light.color;
    push.ambient = glm::vec4(glm::vec3(light.ambient), 0.0F);
    // #487: the sun's CSM, the lighting pass's filter and noise sequence.
    const detail::CsmFrame csm = csm_->prepare(graph, sun.shadows);
    push.csm_filter = detail::CsmBinding::filter_of(sun.csm);
    push.csm_misc = glm::vec4(csm.mode, detail::CsmBinding::noise_offset(sun.frame_index), 0.0F,
                              0.0F);

    // Snapshot the opaque HDR into the persistent scene-colour image and build
    // its blurred mip chain, so transmissive (glass) surfaces can sample what is
    // behind them at a roughness-dependent blur. Skipped when nothing refracts.
    // The graph tracks the image as one unit: its barriers cover every mip, so
    // the copy pass hands the whole chain back in TRANSFER_DST (the layout its
    // usage declares) and the graph transitions it for the fragment stage.
    // Inside the pass, each mip moves to TRANSFER_SRC only while it feeds the
    // next blit (issue #62: mips left in SHADER_READ_ONLY here contradicted
    // the graph's TRANSFER_DST -> SHADER_READ_ONLY transition).
    rhi::ResourceHandle scene_handle{};
    if (any_transmissive) {
        scene_handle = graph.import_image("scene_color", scene_color_.handle(),
                                          scene_color_view_.handle(), hdr_color_format, extent,
                                          VK_IMAGE_LAYOUT_UNDEFINED, // fully overwritten below
                                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        graph.add_pass("scene_copy", rhi::PassType::transfer)
            .reads(hdr, rhi::ResourceUsage::transfer_src)
            .writes(scene_handle, rhi::ResourceUsage::transfer_dst)
            .execute([this, hdr, extent](rhi::PassContext& ctx) {
                const VkCommandBuffer cmd = ctx.cmd();
                const VkImage src = ctx.resolve(hdr).image;
                const VkImage dst = scene_color_.handle();
                const std::uint32_t mips = scene_color_mips_;

                // HDR -> mip 0 (the graph moved every mip to TRANSFER_DST).
                VkImageCopy region{};
                region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                region.extent = {extent.width, extent.height, 1};
                vkCmdCopyImage(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

                // Downsample chain: mip m-1 -> mip m with linear blits.
                std::int32_t pw = static_cast<std::int32_t>(extent.width);
                std::int32_t ph = static_cast<std::int32_t>(extent.height);
                for (std::uint32_t m = 1; m < mips; ++m) {
                    const VkImageMemoryBarrier2 to_src = mip_barrier(
                        dst, m - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                        VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                        VK_ACCESS_2_TRANSFER_READ_BIT);
                    submit_barriers(cmd, {&to_src, 1});

                    const std::int32_t cw = std::max(pw / 2, 1);
                    const std::int32_t ch = std::max(ph / 2, 1);
                    VkImageBlit blit{};
                    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, 1};
                    blit.srcOffsets[1] = {pw, ph, 1};
                    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1};
                    blit.dstOffsets[1] = {cw, ch, 1};
                    vkCmdBlitImage(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                                   VK_FILTER_LINEAR);
                    pw = cw;
                    ph = ch;
                }

                // Hand back: the blit sources (mips 0 .. n-2) return to
                // TRANSFER_DST, the layout the graph tracks for the whole
                // chain (the last mip never left it); the graph's own barrier
                // then takes every mip to SHADER_READ_ONLY for the fragment
                // stage, waiting on these transfer writes and reads.
                std::vector<VkImageMemoryBarrier2> barriers;
                for (std::uint32_t m = 0; m + 1 < mips; ++m) {
                    barriers.push_back(mip_barrier(
                        dst, m, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                        VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                        VK_ACCESS_2_TRANSFER_WRITE_BIT));
                }
                if (!barriers.empty()) submit_barriers(cmd, barriers);
            });
    }

    auto pass = graph.add_pass("transparent", rhi::PassType::graphics);
    pass.writes(depth, rhi::ResourceUsage::depth_attachment) // glass writes depth
        .writes(hdr, rhi::ResourceUsage::color_attachment);
    if (any_transmissive) {
        pass.reads(scene_handle, rhi::ResourceUsage::sampled);
    }
    // Cluster lists written by the cull compute pass, read per fragment.
    read_clustered_lights(pass, lights, rhi::ResourceUsage::buffer_read_fragment);
    if (with_decals) read_clustered_decals(pass, decals);
    // The shadow map and cascades are read per fragment; the graph orders the
    // pass after the cascades' writers and barriers them for the fragment stage.
    detail::CsmBinding::declare(pass, csm, rhi::ResourceUsage::sampled,
                                rhi::ResourceUsage::buffer_read_fragment);
    if (with_media) detail::MediaBinding::declare(pass, media_frame, rhi::ResourceUsage::sampled);
    detail::GiBinding::declare(pass, gi, gi_slots_of(slots_), rhi::ResourceUsage::sampled);
    pass.execute([this, hdr, depth, extent, push, with_media, media_frame, gi,
                  csm](rhi::PassContext& ctx) {
        const VkCommandBuffer cmd = ctx.cmd();
        for (rhi::DescriptorBuffer& d : frame_descriptors_) {
            if (with_media) {
                detail::MediaBinding::write_volumes(d, media_slots_of(slots_), media_frame, ctx);
            }
            gi_->write(d, gi_slots_of(slots_), gi, ctx);
            csm_->write(d, csm_slots_of(slots_), csm, ctx);
        }
        const rhi::ResourceBinding color = ctx.resolve(hdr);
        const rhi::ResourceBinding depth_b = ctx.resolve(depth);

        VkRenderingAttachmentInfo color_attachment{};
        color_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        color_attachment.imageView = color.view;
        color_attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; // keep the opaque result
        color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        VkRenderingAttachmentInfo depth_attachment{};
        depth_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth_attachment.imageView = depth_b.view;
        depth_attachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE; // transmission writes depth

        VkRenderingInfo rendering{};
        rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering.renderArea = {{0, 0}, extent};
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color_attachment;
        rendering.pDepthAttachment = &depth_attachment;

        vkCmdBeginRendering(cmd, &rendering);

        VkViewport viewport{};
        viewport.width = static_cast<float>(extent.width);
        viewport.height = static_cast<float>(extent.height);
        viewport.minDepth = 0.0F;
        viewport.maxDepth = 1.0F;
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        const VkRect2D scissor{{0, 0}, extent};
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        const auto record = [&](const rhi::ManagedPipeline& pipeline, const FrameDraw& fd) {
            const std::array<const rhi::DescriptorBuffer*, 2> sets{
                &frame_descriptors_[fd.descriptor_index],
                applies_decals() ? &decals_->descriptor() : nullptr};
            rhi::DescriptorBuffer::bind_sets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                             pipeline.layout(), 0,
                                             std::span(sets.data(), applies_decals() ? 2U : 1U));
            vkCmdPushConstants(cmd, pipeline.layout(),
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                               sizeof(push), &push);
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &fd.vertex_buffer, &offset);
            vkCmdBindIndexBuffer(cmd, fd.index_buffer, 0, VK_INDEX_TYPE_UINT32);
            // firstInstance selects the instance range (see instancing.slang).
            for (const asset::SubMesh& sm : fd.submeshes) {
                vkCmdDrawIndexed(cmd, sm.index_count, fd.instance_count, sm.index_offset, 0,
                                 fd.first_instance);
            }
        };

        // Transmissive glass first: depth-written and culled like opaque
        // geometry, so the blended draws below depth-test against it.
        bool bound = false;
        for (const FrameDraw& fd : frame_draws_) {
            if (!fd.transmissive) continue;
            if (!bound) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                  transmission_pipeline_.handle());
                bound = true;
            }
            vkCmdSetCullMode(cmd, fd.cull_mode); // doubleSided -> CULL_MODE_NONE
            record(transmission_pipeline_, fd);
        }

        // Alpha-blended draws (supplied back-to-front), two-sided, depth read-only.
        bound = false;
        for (const FrameDraw& fd : frame_draws_) {
            if (fd.transmissive) continue;
            if (!bound) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                  blend_pipeline_.handle());
                bound = true;
            }
            record(blend_pipeline_, fd);
        }

        vkCmdEndRendering(cmd);
    });

    return {};
}

} // namespace engine::renderer
