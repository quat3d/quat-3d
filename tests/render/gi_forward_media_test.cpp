// R15.2: the radiance cache reaches the froxel fog, the ocean surface and
// precipitation (lib/gi_lookup.slang), checked against a cache filled with
// known light (gi_synthetic_cache.hpp). The transparents and particles are
// in gi_forward_test.cpp.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/fog_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/ocean_sim_pass.hpp"
#include "engine/renderer/ocean_surface_pass.hpp"
#include "engine/renderer/precipitation_pass.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/velocity.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/water/ocean_reference.hpp"
#include "engine/weather/precipitation.hpp"
#include "engine/weather/rain_occlusion.hpp"
#include "render/gi_synthetic_cache.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace w = engine::weather;
using engine::core::Error;
using quat::test::gi::UploadTracer;

struct Cache {
    std::optional<r::ProbeVolume> probes;
    std::unique_ptr<UploadTracer> tracer;
};

std::expected<r::RadianceCacheView, Error> add_cache(quat::test::GpuContext& g, rhi::RenderGraph& graph,
                                                     Cache& cache, std::optional<glm::vec3> a,
                                                     const glm::vec3& centre, float intensity,
                                                     float spacing_m = 2.0F) {
    if (!a) return r::RadianceCacheView{};
    auto probes = r::ProbeVolume::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!probes) return std::unexpected(probes.error());
    cache.probes.emplace(std::move(*probes));
    cache.tracer = std::make_unique<UploadTracer>(g, quat::test::gi::constant_light(*a));
    return quat::test::gi::add_synthetic_cache(graph, *cache.probes, *cache.tracer,
                                               quat::test::gi::synthetic_gi(intensity, spacing_m),
                                               centre);
}

// ---- froxel fog ----------------------------------------------------------------

constexpr float     k_fog_far_m = 8.0F;
constexpr float     k_fog_albedo = 0.9F;
constexpr glm::vec3 k_sky_ambient{0.5F, 0.5F, 0.5F};

// The ambient radiance the fog scattered along the view ray at the image
// centre up to `depth_m`: a uniform medium lit by a uniform ambient A
// scatters albedo A (1 - T) toward the camera (the closed form of
// fog_scene.hpp), so A = L / (albedo (1 - T)).
std::expected<glm::vec3, Error> fog_ambient_seen(quat::test::GpuContext& g, std::optional<glm::vec3> a,
                                                 float intensity, float depth_m) {
    auto history = std::make_shared<r::FogHistory>(g.device, g.allocator);
    auto fog = r::FogPass::create(g.device, g.allocator, g.cache, g.shader_dir, history);
    if (!fog) return std::unexpected(fog.error());
    const glm::vec3 eye{0.0F, 1.0F, 0.0F};
    const glm::mat4 view = glm::lookAt(eye, eye + glm::vec3(0.0F, 0.0F, -1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 16.0F / 9.0F, 0.1F, 100.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 vp = proj * view;

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    Cache cache;
    auto gi = add_cache(g, graph, cache, a, eye, intensity);
    if (!gi) return std::unexpected(gi.error());
    r::FogInputs in;
    in.media.extinction = 0.15F;
    in.media.height_falloff = 0.0F;
    in.media.base_height_m = 1000.0F; // uniform
    in.media.anisotropy = 0.0F;
    in.media.albedo = glm::vec3(k_fog_albedo);
    in.media.max_distance_m = k_fog_far_m;
    in.media.ambient = k_sky_ambient;
    in.inv_view_proj = glm::inverse(vp);
    in.prev_view_proj = vp;
    in.camera = eye;
    in.prev_camera = eye;
    in.reset = true;
    in.gi = *gi;
    auto volume = fog->add_to_graph(graph, in);
    if (!volume) return std::unexpected(volume.error());

    constexpr VkExtent3D extent{r::fog_grid_x, r::fog_grid_y, r::fog_grid_z};
    const VkDeviceSize bytes = VkDeviceSize{extent.width} * extent.height * extent.depth * 8;
    auto host = quat::test::host_readback_buffer(g.allocator, bytes);
    if (!host) return std::unexpected(host.error());
    const VkBuffer dst = host->handle();
    const rhi::ResourceHandle src = *volume;
    (void)graph.add_pass("fog_readback", rhi::PassType::transfer)
        .reads(src, rhi::ResourceUsage::transfer_src)
        .execute([src, dst, extent](rhi::PassContext& ctx) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = extent;
            vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(src).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
        });
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = host->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    // The last slice ending at or before depth_m, at the image centre.
    std::uint32_t z = 0;
    while (z + 1 < extent.depth &&
           r::fog_slice_depth(static_cast<float>(z + 2) / static_cast<float>(extent.depth),
                              k_fog_far_m) <= depth_m) {
        ++z;
    }
    const std::size_t texel =
        (static_cast<std::size_t>(z) * extent.height + extent.height / 2) * extent.width +
        extent.width / 2;
    std::uint16_t h[4];
    std::memcpy(h, static_cast<const std::uint8_t*>(host->mapped()) + texel * 8, sizeof(h));
    const glm::vec3 scattered{glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1]),
                              glm::unpackHalf1x16(h[2])};
    const float transmittance = glm::unpackHalf1x16(h[3]);
    if (transmittance > 0.99F) return std::unexpected(Error{"the fog slice holds no medium"});
    return scattered / (k_fog_albedo * (1.0F - transmittance));
}

TEST(GpuGiForwardMedia, FogScattersTheCachesMeanRadiance) {
    QUAT_REQUIRE_GPU(g);
    const glm::vec3 a{0.1F, 0.2F, 0.3F};
    // 5 m ahead lies well inside the cache (11 m to its face, 2 m fade).
    auto off = fog_ambient_seen(*g, std::nullopt, 1.0F, 5.0F);
    ASSERT_OK(off);
    auto on = fog_ambient_seen(*g, a, 1.0F, 5.0F);
    ASSERT_OK(on);
    auto half = fog_ambient_seen(*g, a, 0.5F, 5.0F);
    ASSERT_OK(half);
    for (int c = 0; c < 3; ++c) {
        EXPECT_NEAR((*off)[c], k_sky_ambient[c], 0.02F * k_sky_ambient[c]) << c;
        EXPECT_NEAR((*on)[c], a[c], 0.02F * a[c]) << c;
        EXPECT_NEAR((*half)[c], 0.5F * a[c], 0.02F * a[c]) << c;
    }
}

// ---- ocean ----------------------------------------------------------------------

constexpr VkExtent2D k_ocean_extent{160, 96};

// The ocean of ocean_surface_test.cpp (looking along +z from 6 m, a low sun
// ahead, the flat ambient), with a cache of light `a` over the near water.
std::expected<quat::test::HostImage, Error> ocean(quat::test::GpuContext& g, std::optional<glm::vec3> a) {
    auto sim = r::OceanSimPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!sim) return std::unexpected(sim.error());
    auto surface = r::OceanSurfacePass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!surface) return std::unexpected(surface.error());
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const rhi::ResourceHandle hdr = graph.create_transient_image("hdr", r::hdr_color_format, k_ocean_extent, usage);
    const rhi::ResourceHandle velocity =
        graph.create_transient_image("velocity", r::velocity_format, k_ocean_extent, usage);
    const rhi::ResourceHandle depth = graph.create_transient_image(
        "depth", r::gbuffer_depth_format, k_ocean_extent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(hdr, rhi::ResourceUsage::transfer_dst)
        .writes(velocity, rhi::ResourceUsage::transfer_dst)
        .writes(depth, rhi::ResourceUsage::transfer_dst)
        .execute([hdr, velocity, depth](rhi::PassContext& ctx) {
            const VkClearColorValue sky{{0.25F, 0.5F, 1.0F, 1.0F}};
            const VkClearColorValue zero{{0.0F, 0.0F, 0.0F, 0.0F}};
            const VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &sky, 1, &cr);
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(velocity).image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero,
                                 1, &cr);
            const VkClearDepthStencilValue d{1.0F, 0};
            const VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            vkCmdClearDepthStencilImage(ctx.cmd(), ctx.resolve(depth).image,
                                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &d, 1, &dr);
        });
    r::OceanSimInputs si;
    si.surface.spectrum.wind_speed = 8.0F;
    auto out = sim->add_to_graph(graph, si);
    if (!out) return std::unexpected(out.error());
    const glm::dvec3 eye(3.0, 6.0, -2.0);
    // The cache's lower half covers the water from 3 m to 18 m ahead.
    Cache cache;
    auto gi = add_cache(g, graph, cache, a, glm::vec3(3.0F, 0.0F, 8.0F), 1.0F);
    if (!gi) return std::unexpected(gi.error());
    const glm::mat4 view = glm::lookAt(glm::vec3(eye), glm::vec3(eye) + glm::vec3(0.0F, -0.05F, 1.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 160.0F / 96.0F, 0.1F, 20000.0F);
    proj[1][1] *= -1.0F;
    r::OceanSurfaceInputs in;
    in.sim = &*out;
    in.eye = eye;
    in.wave_extent_m = 3.0F * engine::water::significant_height(si.surface.spectrum);
    in.view_proj = proj * view;
    in.motion.prev_view_proj = in.view_proj;
    in.light.direction = glm::vec4(glm::normalize(glm::vec3(0.0F, 0.15F, 1.0F)), 0.0F);
    in.light.color = glm::vec4(1.0F, 0.9F, 0.8F, 4.0F);
    in.light.ambient = glm::vec4(0.2F, 0.3F, 0.4F, 0.0F);
    in.lod.view_distance_m = 8000.0F;
    in.gi = *gi;
    if (auto ok = surface->add_to_graph(graph, hdr, velocity, depth, k_ocean_extent, in); !ok) {
        return std::unexpected(ok.error());
    }
    return quat::test::render_to_host(g, graph, hdr, k_ocean_extent, 8);
}

TEST(GpuGiForwardMedia, NearWaterTakesTheCacheAndFarWaterTheSky) {
    QUAT_REQUIRE_GPU(g);
    auto off = ocean(*g, std::nullopt);
    ASSERT_OK(off);
    // A cache holding exactly the flat ambient changes nothing (its
    // irradiance replaces an equal one, and the specular ratio is 1).
    auto same = ocean(*g, glm::vec3(0.2F, 0.3F, 0.4F));
    ASSERT_OK(same);
    // A dark cache darkens the water it covers (no sky light in the water
    // column or on the foam, no sky in its reflection) and only that; the
    // sun's glitter and the refracted background stay.
    auto dark = ocean(*g, glm::vec3(0.0F));
    ASSERT_OK(dark);
    const auto sum = [](const glm::vec4& c) { return c.r + c.g + c.b; };
    float near_off = 0.0F;
    float near_dark = 0.0F;
    for (std::uint32_t y = 0; y < k_ocean_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_ocean_extent.width; ++x) {
            const glm::vec4 o = off->rgba16f(x, y);
            const glm::vec4 s = same->rgba16f(x, y);
            for (int c = 0; c < 3; ++c) {
                ASSERT_NEAR(s[c], o[c], 2e-3F * std::abs(o[c]) + 1e-5F) << x << ", " << y;
            }
            const glm::vec4 d = dark->rgba16f(x, y);
            if (y >= k_ocean_extent.height - 6) {
                near_off += sum(o);
                near_dark += sum(d);
            } else if (y < k_ocean_extent.height / 2 + 6) {
                // The horizon and the water out to ~80 m: beyond the cache.
                ASSERT_EQ(d, o) << x << ", " << y;
            }
        }
    }
    EXPECT_LT(near_dark, 0.85F * near_off);
}

// ---- precipitation ------------------------------------------------------------

constexpr VkExtent2D k_rain_extent{96, 64};

// Rain (ocean of streaks around a camera 1.7 m up) drawn over black, the
// sky light from the flat ambient, with a cache of light `a` around the
// camera; the summed HDR.
std::expected<float, Error> rain(quat::test::GpuContext& g, std::optional<glm::vec3> a) {
    auto pass = r::PrecipitationPass::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!pass) return std::unexpected(pass.error());
    r::PrecipitationFrame f;
    f.camera = {0.0F, 1.7F, 0.0F};
    f.camera_forward = {0.0F, 0.0F, -1.0F};
    f.view = glm::lookAt(f.camera, glm::vec3(0.0F, 1.2F, -10.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    f.proj = glm::perspective(glm::radians(60.0F), 1.5F, 0.1F, 500.0F);
    f.proj[1][1] *= -1.0F;
    f.extent = k_rain_extent;
    f.time_s = 3.0;
    f.intensity = 1.0F;
    f.temperature_c = 12.0F;
    f.wind_mean = {2.0F, 0.0F, 1.0F};
    f.occlusion = w::rain_occlusion_frame(f.camera, {0.0F, -1.0F, 0.0F});
    f.sun.direction = glm::vec4(glm::normalize(glm::vec3(0.3F, 0.8F, 0.2F)), 0.0F);
    f.sun.color = glm::vec4(1.0F, 1.0F, 1.0F, 0.0F); // the sky light alone
    f.far_layer = false;

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const VkImageUsageFlags color = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const rhi::ResourceHandle hdr = graph.create_transient_image("hdr", r::hdr_color_format, k_rain_extent, color);
    const rhi::ResourceHandle depth = graph.create_transient_image(
        "depth", r::gbuffer_depth_format, k_rain_extent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(hdr, rhi::ResourceUsage::transfer_dst)
        .writes(depth, rhi::ResourceUsage::transfer_dst)
        .execute([=](rhi::PassContext& ctx) {
            const VkClearColorValue black{};
            const VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1,
                                 &cr);
            const VkClearDepthStencilValue far{1.0F, 0};
            const VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            vkCmdClearDepthStencilImage(ctx.cmd(), ctx.resolve(depth).image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                        &far, 1, &dr);
        });
    // A cache covering the near layer of drops (+-14 m around the camera
    // across, +-9 m up and down) and much of the mid layer: probes 8 m
    // apart, +-44 m across by +-20 m.
    Cache cache;
    auto gi = add_cache(g, graph, cache, a, f.camera, 1.0F, 8.0F);
    if (!gi) return std::unexpected(gi.error());
    r::PrecipitationTargets t;
    t.hdr = hdr;
    t.depth = depth;
    t.gi = *gi;
    auto out = pass->add_to_graph(graph, 0, f, t);
    if (!out) return std::unexpected(out.error());
    auto img = quat::test::render_to_host(g, graph, hdr, k_rain_extent, 8);
    if (!img) return std::unexpected(img.error());
    float total = 0.0F;
    for (std::uint32_t y = 0; y < k_rain_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_rain_extent.width; ++x) {
            const glm::vec4 c = img->rgba16f(x, y);
            total += c.r + c.g + c.b;
        }
    }
    return total;
}

TEST(GpuGiForwardMedia, RainTakesTheCachesLight) {
    QUAT_REQUIRE_GPU(g);
    // Without IBL the drops' sky light is the pass's flat ambient
    // (0.08, 0.09, 0.1). Most of the frame's light is the precipitation
    // haze, a screen-wide term that stays on the sky (it integrates the view
    // ray to the scene, far beyond the cache), so the drops are measured by
    // differences: a cache holding the flat ambient changes nothing, and the
    // cache's light enters each drop linearly (lerp(sky, cache, coverage)),
    // so a cache 10x the flat ambient adds 9x what a dark cache removes,
    // whatever the drops' coverage.
    auto off = rain(*g, std::nullopt);
    ASSERT_OK(off);
    auto same = rain(*g, glm::vec3(0.08F, 0.09F, 0.1F));
    ASSERT_OK(same);
    auto dark = rain(*g, glm::vec3(0.0F));
    ASSERT_OK(dark);
    auto bright = rain(*g, glm::vec3(0.8F, 0.9F, 1.0F));
    ASSERT_OK(bright);
    EXPECT_NEAR(*same, *off, 2e-4F * *off);
    const float removed = *off - *dark;
    EXPECT_GT(removed, 5e-3F * *off) << "the covered drops lose their sky light";
    EXPECT_NEAR((*bright - *off) / removed, 9.0F, 0.45F);
}

} // namespace
