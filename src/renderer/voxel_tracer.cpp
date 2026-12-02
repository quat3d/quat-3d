// VoxelTracer's probe rays (R15.1): gi_probe_trace marches every probe's
// rays through the voxel scene voxel_scene.cpp built and writes the ray
// results ProbeVolume folds into the cache.

#include <array>
#include <cstring>
#include <span>
#include <utility>

#include "engine/core/profile.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "voxel_tracer_impl.hpp"

namespace engine::renderer {

namespace {

constexpr VkImageLayout k_ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
constexpr VkImageLayout k_general = VK_IMAGE_LAYOUT_GENERAL;
// Environment mip the misses read: one step blurrier than the mirror image,
// so the few rays that catch the sun disc do not spike a probe.
constexpr float k_miss_lod = 1.0F;
// How far past the voxel volume rays march the terrain tiles (m).
constexpr float k_far_march_m = 600.0F;

enum TraceSlot : std::uint8_t {
    t_volume, t_voxels, t_trace, t_albedo, t_normals, t_emission, t_positions, t_planes,
    t_irradiance, t_visibility,
    t_data, t_linear, t_environment, t_sky_irradiance, t_ibl_sampler, t_transmittance,
    t_cluster_params, t_lights, t_rays, t_heights, t_count
};
constexpr std::array<rhi::BindingRequest, t_count> k_trace{{
    {"g_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_voxels", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_trace", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_vox_albedo", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_vox_normals", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_vox_emission", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_vox_positions", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_vox_planes", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_visibility", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_linear_clamp", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_environment", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_sky_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_ibl_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_transmittance_lut", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_cluster_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_lights", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_rays", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_heights", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
}};

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"gi voxel tracer: " + std::move(what)});
}

} // namespace

std::expected<void, core::Error> build_voxel_trace_kernel(VoxelTracer::Impl& impl,
                                                          rhi::PipelineCache& cache,
                                                          const std::string& cooked_shader_dir) {
    auto built = detail::build_compute_kernel(*impl.device, impl.fns, cache, cooked_shader_dir,
                                              "gi_probe_trace", k_trace, 0, "gi voxel tracer");
    if (!built) return std::unexpected(built.error());
    impl.trace = std::move(*built);
    return {};
}

std::expected<void, core::Error> VoxelTracer::trace(rhi::RenderGraph& graph,
                                                    const ProbeTraceFrame& frame) {
    if (!impl_) return fail("not created");
    Impl& s = *impl_;
    QUAT_ZONE_N("gi_voxel_trace");
    if (frame.slot >= s.slots.size()) return fail("frame slot out of range");
    if (frame.lighting == nullptr) return fail("no lighting");
    if (!s.h_albedo.valid()) return fail("trace() before prepare()");
    Impl::FrameSlot& slot = s.slots[frame.slot];
    const GiLighting& light = *frame.lighting;
    const bool ibl = light.ibl.valid();
    GiTraceConstants c;
    c.sun_dir = {light.sun_to, static_cast<float>(light.sky_mode)};
    c.sun_radiance = {light.sun_radiance, ibl ? 1.0F : 0.0F};
    c.ambient = {light.ambient, light.ibl_intensity};
    c.misc = {k_miss_lod, light.lights.valid() ? 1.0F : 0.0F,
              static_cast<float>(s.terrain_tiles.size()), k_far_march_m};
    for (std::size_t i = 0; i < s.terrain_tiles.size(); ++i) c.tiles[i] = s.terrain_tiles[i].placement;
    std::memcpy(slot.trace_constants.mapped(), &c, sizeof(c));
    if (auto f = slot.trace_constants.flush(0, sizeof(c)); !f) return std::unexpected(f.error());

    const IblViewSet maps = ibl ? light.ibl : s.fallback_ibl.views();
    // The (black) fallback LUT stands in for the transmittance LUT outside
    // sky mode 2 (never sampled then).
    const VkImageView transmittance =
        light.transmittance != VK_NULL_HANDLE ? light.transmittance : maps.brdf_lut;
    const ClusteredLightBuffers cl =
        light.lights.valid() ? light.lights.buffers : s.empty_lights.buffers();
    const std::uint32_t probes = static_cast<std::uint32_t>(frame.cascade.probe_count());
    const std::uint32_t columns = frame.ray_columns;
    const rhi::ResourceHandle albedo = s.h_albedo;
    const rhi::ResourceHandle normals = s.h_normals;
    const rhi::ResourceHandle emission = s.h_emission;
    const rhi::ResourceHandle positions = s.h_positions;
    const rhi::ResourceHandle planes = s.h_planes;
    Impl* impl = &s;
    Impl::FrameSlot* fs = &slot;
    const ProbeTraceFrame job = frame;
    std::array<VkImageView, gi_terrain_tiles> heights{};
    heights.fill(maps.brdf_lut); // never sampled past misc.z tiles
    for (std::size_t i = 0; i < s.terrain_tiles.size(); ++i) heights[i] = s.terrain_tiles[i].view;
    auto pass = graph.add_pass("gi_probe_trace", rhi::PassType::compute);
    pass.reads(albedo, rhi::ResourceUsage::sampled_compute)
        .reads(normals, rhi::ResourceUsage::sampled_compute)
        .reads(emission, rhi::ResourceUsage::sampled_compute)
        .reads(positions, rhi::ResourceUsage::sampled_compute)
        .reads(planes, rhi::ResourceUsage::sampled_compute)
        .reads(frame.irradiance, rhi::ResourceUsage::sampled_compute)
        .reads(frame.visibility, rhi::ResourceUsage::sampled_compute)
        .reads(frame.probe_data, rhi::ResourceUsage::sampled_compute)
        .writes(frame.rays, rhi::ResourceUsage::storage_write);
    read_clustered_lights(pass, light.lights, rhi::ResourceUsage::buffer_read_compute);
    pass.execute([impl, fs, job, albedo, normals, emission, positions, planes, maps, transmittance,
                  cl, probes, columns, heights](rhi::PassContext& ctx) {
        const auto& k = impl->trace.slots;
        rhi::DescriptorBuffer& d = fs->trace;
        d.write_uniform_buffer(k[t_volume], job.volume_constants, sizeof(GpuProbeVolume));
        d.write_uniform_buffer(k[t_voxels], fs->voxel_address, sizeof(GpuVoxelCascade));
        d.write_uniform_buffer(k[t_trace], fs->trace_address, sizeof(GiTraceConstants));
        d.write_sampled_image(k[t_albedo], ctx.resolve(albedo).view, k_ro);
        d.write_sampled_image(k[t_normals], ctx.resolve(normals).view, k_ro);
        d.write_sampled_image(k[t_emission], ctx.resolve(emission).view, k_ro);
        d.write_sampled_image(k[t_positions], ctx.resolve(positions).view, k_ro);
        d.write_sampled_image(k[t_planes], ctx.resolve(planes).view, k_ro);
        d.write_sampled_image(k[t_irradiance], ctx.resolve(job.irradiance).view, k_ro);
        d.write_sampled_image(k[t_visibility], ctx.resolve(job.visibility).view, k_ro);
        d.write_sampled_image(k[t_data], ctx.resolve(job.probe_data).view, k_ro);
        d.write_sampler(k[t_linear], impl->clamp_sampler.handle());
        d.write_sampled_image(k[t_environment], maps.prefiltered, k_ro);
        d.write_sampled_image(k[t_sky_irradiance], maps.irradiance, k_ro);
        d.write_sampler(k[t_ibl_sampler], maps.sampler);
        d.write_sampled_image(k[t_transmittance], transmittance, k_ro);
        d.write_uniform_buffer(k[t_cluster_params], cl.params, cl.params_size);
        d.write_storage_buffer(k[t_lights], cl.lights, cl.lights_size);
        d.write_storage_image(k[t_rays], ctx.resolve(job.rays).view, k_general);
        for (std::uint32_t i = 0; i < gi_terrain_tiles; ++i) {
            d.write_sampled_image(k[t_heights], heights[i], k_ro, i);
        }
        impl->trace.dispatch(ctx.cmd(), d, nullptr, detail::groups_of(columns, 32), probes, 1);
    });
    return {};
}

} // namespace engine::renderer
