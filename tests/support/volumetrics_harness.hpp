#pragma once

// Shared GPU harness for the volumetrics tests (R13.3 / R13.4): renders the
// aerial perspective, the volumetric clouds and the atmospherics composite
// headless for a camera over an empty (sky-only) or flat-depth scene, frame
// after frame with the temporal histories alive, and reads the results back.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vulkan/vulkan.h>

#include "engine/renderer/aerial_perspective_pass.hpp"
#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/atmospherics_pass.hpp"
#include "engine/renderer/cloud_noise_pass.hpp"
#include "engine/renderer/cloud_reference.hpp"
#include "engine/renderer/fog_pass.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/volumetric_cloud_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace quat::test {

struct VolumetricsScene {
    glm::vec3 camera{0.0F, 2.0F, 0.0F};
    glm::vec3 target{0.0F, 2.6F, -10.0F}; // looking north, a little up
    float     fov_deg = 70.0F;
    glm::vec3 sun_to = glm::normalize(glm::vec3(0.4F, 0.5F, -0.6F));
    // The sky-view LUT's lights besides the sun (the moon, the night-sky floor).
    engine::renderer::SkyLights sky_lights{};
    engine::renderer::CloudSettings clouds{};
    // The ground under the clouds (the bounce light their bases see).
    glm::vec3  ground_albedo = engine::renderer::k_cloud_ground_albedo;
    VkExtent2D extent{320, 180};
    float      scene_depth = 1.0F; // depth-buffer value everywhere (1 = sky)
    // An occluder: the pixels left of column `occluder_x` (0 = none) hold
    // depth `occluder_depth` instead, a hard vertical silhouette.
    std::uint32_t occluder_x = 0;
    float         occluder_depth = 1.0F;
    bool       atmosphere = true;  // aerial perspective + clouds
    // Fog (R13.3): runs FogPass when `fog` is set.
    bool                                       fog = false;
    engine::renderer::FogMedia                 media{};
    std::vector<engine::renderer::FogVolumeGpu> volumes;
    // Run R10.1's light cull (no lights) and hand its clustered grid to the
    // fog, which then bins the volumes into it (#212); off: no grid, every
    // froxel tests every volume.
    bool       cluster_fog_volumes = false;
    // FogInputs::volume_bin_capacity (0: the default).
    std::uint32_t fog_bin_capacity = 0;
    float         cluster_far_m = 5000.0F; // the clustered grid's far plane
    glm::vec4  background{0.0F, 0.0F, 0.0F, 1.0F}; // HDR clear colour
    // The frame's pre-exposure (R22.2.1): the volumes are stored scaled by
    // it (the clouds and the aerial perspective in LUT units times it) and
    // their histories are rescaled when it changes between frames.
    float      pre_exposure = 1.0F;
    // R27.4, as VolumetricsRuntime does it: the camera's altitude in the
    // atmosphere (its world height plus the origin's altitude) reaches the
    // AP volume and the fog's sun tint, and with `fog_in_ap` (needs
    // `atmosphere` and `fog`) the height fog past the froxel grid is
    // integrated in the AP volume, the composite's analytic fog covering
    // the sky only. The fog's sun goes through the transmittance LUT.
    bool       fog_in_ap = false;
    engine::renderer::AtmosphereSettings atmosphere_settings{};
    // IBL diffuse cube for the fog's ambient (with media.ibl_intensity).
    VkImageView irradiance = VK_NULL_HANDLE;
};

// The scene camera's view-projection (Vulkan clip space, depth [0, 1]): the
// harness renders with it, and CPU references reconstruct pixel rays from it.
[[nodiscard]] inline glm::mat4 scene_view_proj(const VolumetricsScene& scene) {
    const float aspect = static_cast<float>(scene.extent.width) /
                         static_cast<float>(scene.extent.height);
    glm::mat4 proj = glm::perspective(glm::radians(scene.fov_deg), aspect, 0.1F, 5000.0F);
    proj[1][1] *= -1.0F; // Vulkan clip space, as the engine's cameras
    const glm::mat4 view = glm::lookAt(scene.camera, scene.target, glm::vec3(0, 1, 0));
    return proj * view;
}

// One frame's readbacks: the accumulated clouds (cloud extent) and the
// composite over a constant background (render extent).
struct VolumetricsFrame {
    HostImage clouds;    // RGBA16F: rgb luminance (LUT units x pre-exposure), a transmittance
    HostImage composite; // RGBA16F
};

class VolumetricsHarness {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<VolumetricsHarness>, engine::core::Error>
    create(GpuContext& g) {
        auto h = std::make_unique<VolumetricsHarness>(g);
        auto atmos = engine::renderer::AtmospherePass::create(g.device, g.allocator, g.cache,
                                                              g.shader_dir);
        if (!atmos) return std::unexpected(atmos.error());
        h->atmosphere_ = std::move(*atmos);
        auto noise = engine::renderer::CloudNoisePass::create(g.device, g.allocator, g.cache,
                                                              g.shader_dir);
        if (!noise) return std::unexpected(noise.error());
        h->noise_ = std::move(*noise);
        h->history_ = std::make_shared<engine::renderer::CloudHistory>(g.device, g.allocator, 1);
        auto ap = engine::renderer::AerialPerspectivePass::create(g.device, g.allocator, g.cache,
                                                                  g.shader_dir);
        if (!ap) return std::unexpected(ap.error());
        h->ap_ = std::move(*ap);
        auto clouds = engine::renderer::VolumetricCloudPass::create(g.device, g.allocator, g.cache,
                                                                    g.shader_dir, h->history_);
        if (!clouds) return std::unexpected(clouds.error());
        h->clouds_ = std::move(*clouds);
        auto comp = engine::renderer::AtmosphericsPass::create(g.device, g.allocator, g.cache,
                                                               g.shader_dir);
        if (!comp) return std::unexpected(comp.error());
        h->composite_ = std::move(*comp);
        h->fog_history_ = std::make_shared<engine::renderer::FogHistory>(g.device, g.allocator);
        auto fog = engine::renderer::FogPass::create(g.device, g.allocator, g.cache, g.shader_dir,
                                                     h->fog_history_);
        if (!fog) return std::unexpected(fog.error());
        h->fog_ = std::move(*fog);
        auto cull = engine::renderer::LightCullPass::create(g.device, g.allocator, g.cache,
                                                            g.shader_dir);
        if (!cull) return std::unexpected(cull.error());
        h->light_cull_ = std::move(*cull);
        return h;
    }

    explicit VolumetricsHarness(GpuContext& g) : g_(&g) {}

    // Renders frame `frame` of `scene` (the clouds' clock at `time_s`).
    [[nodiscard]] std::expected<VolumetricsFrame, engine::core::Error>
    render(const VolumetricsScene& scene, std::uint64_t frame, float time_s) {
        namespace r = engine::renderer;
        GpuContext& g = *g_;
        if (auto s = atmosphere_->ensure_skyview(scene.sun_to, scene.sky_lights); !s) {
            return std::unexpected(s.error());
        }
        const glm::mat4 vp = scene_view_proj(scene);
        r::CloudSettings c = scene.clouds;
        c.time_s = time_s;
        const r::CloudLayerGpu layer =
            r::make_cloud_layer(c, false, scene.camera,
                                r::CloudLights{.sun_to = scene.sun_to,
                                               .ground_albedo = scene.ground_albedo});

        engine::rhi::TransientImagePool pool(g.device, g.allocator);
        engine::rhi::RenderGraph graph(pool);
        const engine::rhi::ResourceHandle depth = graph.create_transient_image(
            "test_depth", VK_FORMAT_D32_SFLOAT, scene.extent,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        const engine::rhi::ResourceHandle hdr = graph.create_transient_image(
            "test_hdr", VK_FORMAT_R16G16B16A16_SFLOAT, scene.extent,
            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        const float clear_depth = scene.scene_depth;
        const glm::vec4 bg = scene.background;
        // The occluder's depth texels, copied over the cleared depth.
        const std::uint32_t occ_w = std::min(scene.occluder_x, scene.extent.width);
        VkBuffer occ_buffer = VK_NULL_HANDLE;
        if (occ_w > 0) {
            const std::size_t n = static_cast<std::size_t>(occ_w) * scene.extent.height;
            auto buf = g.allocator.create_staging_buffer(n * sizeof(float));
            if (!buf) return std::unexpected(buf.error());
            std::vector<float> texels(n, scene.occluder_depth);
            std::memcpy(buf->mapped(), texels.data(), n * sizeof(float));
            if (auto f = buf->flush(0, n * sizeof(float)); !f) return std::unexpected(f.error());
            occluder_ = std::move(*buf);
            occ_buffer = occluder_->handle();
        }
        const VkExtent2D extent = scene.extent;
        (void)graph.add_pass("test_clear", engine::rhi::PassType::transfer)
            .writes(depth, engine::rhi::ResourceUsage::transfer_dst)
            .writes(hdr, engine::rhi::ResourceUsage::transfer_dst)
            .execute([depth, hdr, clear_depth, bg, occ_buffer, occ_w,
                      extent](engine::rhi::PassContext& ctx) {
                const VkClearDepthStencilValue dv{clear_depth, 0};
                const VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
                const VkImage depth_image = ctx.resolve(depth).image;
                vkCmdClearDepthStencilImage(ctx.cmd(), depth_image,
                                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dv, 1, &dr);
                if (occ_buffer != VK_NULL_HANDLE) {
                    // The clear before the copy (both transfer writes).
                    VkImageMemoryBarrier2 b{};
                    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
                    b.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
                    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
                    b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    b.image = depth_image;
                    b.subresourceRange = dr;
                    VkDependencyInfo dep{};
                    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                    dep.imageMemoryBarrierCount = 1;
                    dep.pImageMemoryBarriers = &b;
                    vkCmdPipelineBarrier2(ctx.cmd(), &dep);
                    VkBufferImageCopy region{};
                    region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
                    region.imageExtent = {occ_w, extent.height, 1};
                    vkCmdCopyBufferToImage(ctx.cmd(), occ_buffer, depth_image,
                                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
                }
                const VkClearColorValue cv{{bg.r, bg.g, bg.b, bg.a}};
                const VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cv, 1, &cr);
            });
        r::AtmosphericsInputs ai;
        ai.hdr = hdr;
        ai.depth = depth;
        ai.extent = scene.extent;
        ai.inv_view_proj = glm::inverse(vp);
        ai.camera = scene.camera;
        ai.pre_exposure = scene.pre_exposure;
        ai.irradiance = scene.irradiance;
        const float prev_pre = has_prev_ ? prev_pre_exposure_ : scene.pre_exposure;
        if (scene.atmosphere) {
            r::AerialPerspectiveInputs api;
            api.inv_view_proj = glm::inverse(vp);
            api.sun_to = scene.sun_to;
            api.transmittance = atmosphere_->transmittance_view();
            api.multiscatter = atmosphere_->multiscatter_view();
            api.output_scale = scene.pre_exposure;
            api.camera_radius_km =
                r::atmosphere_camera_radius_km(scene.atmosphere_settings, scene.camera.y);
            api.camera_y_m = scene.camera.y;
            if (scene.fog_in_ap && scene.fog && scene.media.extinction > 0.0F) {
                api.fog_extinction = scene.media.extinction;
                api.fog_height_falloff = scene.media.height_falloff;
                api.fog_base_height_m = scene.media.base_height_m;
                api.fog_anisotropy = scene.media.anisotropy;
                api.fog_albedo = scene.media.albedo;
                api.fog_start_m = scene.media.max_distance_m;
                api.fog_sun_radiance = scene.media.sun_radiance;
                api.fog_ambient = scene.media.ambient;
                // As VolumetricsRuntime: the volume in HDR units (the sky-view
                // LUT scale x pre-exposure), so the air in front and the fog
                // compare in the same units.
                api.sky_scale = 8.0F;
                api.output_scale = 8.0F * scene.pre_exposure;
            }
            auto apv = ap_.add_to_graph(graph, api);
            if (!apv) return std::unexpected(apv.error());
            r::VolumetricCloudInputs ci;
            ci.layer = layer;
            ci.inv_view_proj = glm::inverse(vp);
            ci.prev_view_proj = has_prev_ ? prev_vp_ : vp;
            ci.camera = scene.camera;
            ci.drift_m = has_prev_
                             ? (glm::vec2(layer.offset.x, layer.offset.y) - prev_anchor_) * -1000.0F
                             : glm::vec2(0.0F);
            ci.frame_index = frame;
            ci.reset = !has_prev_;
            ci.march_steps = scene.clouds.march_steps;
            ci.depth = depth;
            ci.render_extent = scene.extent;
            ci.aerial_perspective = *apv;
            ci.transmittance = atmosphere_->transmittance_view();
            ci.skyview = atmosphere_->skyview_view();
            ci.output_scale = scene.pre_exposure;
            ci.history_rescale = scene.pre_exposure / prev_pre;
            auto cimg = clouds_.add_to_graph(graph, ci, *noise_);
            if (!cimg) return std::unexpected(cimg.error());
            ai.aerial_perspective = *apv;
            ai.clouds = *cimg;
        }
        if (scene.fog) {
            r::FogInputs fi;
            fi.media = scene.media;
            if (scene.fog_in_ap) {
                fi.media.camera_radius_km =
                    r::atmosphere_camera_radius_km(scene.atmosphere_settings, scene.camera.y);
                fi.transmittance = atmosphere_->transmittance_view();
                ai.transmittance = atmosphere_->transmittance_view();
                ai.height_fog_sky_only = scene.atmosphere;
            }
            fi.volumes = scene.volumes;
            engine::renderer::ClusteredLights clusters{};
            if (scene.cluster_fog_volumes) {
                const float aspect = static_cast<float>(scene.extent.width) /
                                     static_cast<float>(scene.extent.height);
                glm::mat4 proj = glm::perspective(glm::radians(scene.fov_deg), aspect, 0.1F,
                                                  scene.cluster_far_m);
                proj[1][1] *= -1.0F;
                const glm::mat4 view = glm::lookAt(scene.camera, scene.target, glm::vec3(0, 1, 0));
                auto culled = light_cull_->add_to_graph(graph, view, proj, {});
                if (!culled) return std::unexpected(culled.error());
                clusters = *culled;
                fi.lights = &clusters;
                fi.volume_bin_capacity = scene.fog_bin_capacity;
            }
            fi.inv_view_proj = glm::inverse(vp);
            fi.prev_view_proj = has_prev_ ? prev_vp_ : vp;
            fi.camera = scene.camera;
            fi.prev_camera = scene.camera;
            fi.frame_index = frame;
            fi.reset = !has_prev_;
            fi.pre_exposure = scene.pre_exposure;
            fi.irradiance = scene.irradiance;
            fi.previous_pre_exposure = prev_pre;
            auto fv = fog_.add_to_graph(graph, fi);
            if (!fv) return std::unexpected(fv.error());
            ai.fog = *fv;
            ai.media = fi.media;
            ai.height_fog = scene.media.extinction > 0.0F;
        }
        prev_vp_ = vp;
        prev_pre_exposure_ = scene.pre_exposure;
        prev_anchor_ = glm::vec2(layer.offset.x, layer.offset.y);
        has_prev_ = true;
        if (auto a = composite_.add_to_graph(graph, ai); !a) return std::unexpected(a.error());
        if (!ai.clouds.valid()) {
            auto comp = render_to_host(g, graph, hdr, scene.extent, 8);
            if (!comp) return std::unexpected(comp.error());
            VolumetricsFrame out;
            out.composite = std::move(*comp);
            return out;
        }
        const r::CloudImage cloud_image = ai.clouds;

        // Read the clouds (cloud extent) in a pass of its own, then the composite.
        const VkExtent2D ce = r::cloud_extent(scene.extent);
        auto rb = host_readback_buffer(g.allocator, static_cast<VkDeviceSize>(ce.width) * ce.height * 8);
        if (!rb) return std::unexpected(rb.error());
        const VkBuffer dst = rb->handle();
        const engine::rhi::ResourceHandle cloud_color = cloud_image.color;
        (void)graph.add_pass("test_cloud_readback", engine::rhi::PassType::transfer)
            .reads(cloud_color, engine::rhi::ResourceUsage::transfer_src)
            .execute([=](engine::rhi::PassContext& ctx) {
                VkBufferImageCopy region{};
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                region.imageExtent = {ce.width, ce.height, 1};
                vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(cloud_color).image,
                                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
            });
        auto comp = render_to_host(g, graph, hdr, scene.extent, 8);
        if (!comp) return std::unexpected(comp.error());
        if (auto inv = rb->invalidate_mapped(); !inv) return std::unexpected(inv.error());
        VolumetricsFrame out;
        out.composite = std::move(*comp);
        out.clouds.extent = ce;
        out.clouds.bytes_per_pixel = 8;
        out.clouds.bytes.resize(static_cast<std::size_t>(ce.width) * ce.height * 8);
        std::memcpy(out.clouds.bytes.data(), rb->mapped(), out.clouds.bytes.size());
        return out;
    }

    void reset_history() { has_prev_ = false; }

    // The last frame's aerial perspective volume and the atmosphere's LUTs
    // (idle in SHADER_READ_ONLY_OPTIMAL after render()), for readback.
    [[nodiscard]] VkImage aerial_perspective_image() const { return ap_.volume_image(); }
    [[nodiscard]] const engine::renderer::AtmospherePass& atmosphere() const { return *atmosphere_; }

private:
    GpuContext*                                    g_;
    std::optional<engine::renderer::AtmospherePass> atmosphere_;
    std::optional<engine::renderer::CloudNoisePass> noise_;
    std::shared_ptr<engine::renderer::CloudHistory> history_;
    engine::renderer::AerialPerspectivePass         ap_;
    engine::renderer::VolumetricCloudPass           clouds_;
    engine::renderer::AtmosphericsPass              composite_;
    std::shared_ptr<engine::renderer::FogHistory>   fog_history_;
    engine::renderer::FogPass                       fog_;
    std::optional<engine::renderer::LightCullPass>  light_cull_;
    glm::mat4 prev_vp_{1.0F};
    float     prev_pre_exposure_ = 1.0F;
    glm::vec2 prev_anchor_{0.0F};
    bool      has_prev_ = false;
    // The occluder's depth upload, kept until the next frame's (the render
    // waits for its graph, so one frame is the lifetime it needs).
    std::optional<engine::rhi::GpuBuffer> occluder_;
};

// Writes an RGBA16F image as a tonemapped (Reinhard, sRGB-ish gamma) PPM —
// a debugging aid enabled with QUAT_TEST_DUMP_DIR.
inline void dump_ppm(const HostImage& img, const std::string& name, float scale) {
    const char* dir = std::getenv("QUAT_TEST_DUMP_DIR");
    if (dir == nullptr) return;
    std::ofstream f(std::string(dir) + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << img.extent.width << " " << img.extent.height << "\n255\n";
    for (std::uint32_t y = 0; y < img.extent.height; ++y) {
        for (std::uint32_t x = 0; x < img.extent.width; ++x) {
            const glm::vec3 c = glm::vec3(img.rgba16f(x, y)) * scale;
            for (int k = 0; k < 3; ++k) {
                const float t = c[k] / (1.0F + c[k]);
                f.put(static_cast<char>(static_cast<unsigned char>(
                    glm::clamp(std::pow(t, 1.0F / 2.2F), 0.0F, 1.0F) * 255.0F + 0.5F)));
            }
        }
    }
}

} // namespace quat::test
