// The cloud shadow map (R13.1; R13.4 cloud model): its light-space frame on
// the CPU, and the GPU map against the CPU reference of the cloud density
// (cloud_reference over the CPU-baked noise), texel by texel.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/cloud_noise.hpp"
#include "support/cloud_noise_readback.hpp"
#include "engine/renderer/cloud_noise_pass.hpp"
#include "engine/renderer/cloud_reference.hpp"
#include "engine/renderer/cloud_settings.hpp"
#include "engine/renderer/cloud_shadow_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;

// The cloud shadow map's texel (km): the footprint its samples stand for.
constexpr float k_texel_km =
    r::cloud_shadow_extent_m / static_cast<float>(r::cloud_shadow_resolution) * 0.001F;

[[nodiscard]] r::CloudSettings overcast() {
    r::CloudSettings c;
    c.coverage = 0.6F;
    c.density = 40.0F;
    c.time_s = 0.0F;
    c.offset_km = {12.3F, -4.5F};
    return c;
}

// The layer the frame builds for `c` (world-anchored at its offset).
[[nodiscard]] r::CloudLayerGpu layer_of(const r::CloudSettings& c, const glm::vec3& sun) {
    return r::make_cloud_layer(c, true, glm::vec3(0.0F), r::CloudLights{.sun_to = sun});
}

// The CPU-baked noise (shared by the tests of this file).
const r::cloud_noise::Volumes& noise() {
    static const r::cloud_noise::Volumes v = r::cloud_noise::bake_cpu();
    return v;
}

// Camera-relative km offset of a shadow-map texel line point, in the frame
// the map integrates (the camera stands 0.2 km above the cloud frame's ground).
[[nodiscard]] glm::vec3 rel_km(const glm::vec3& world, const glm::vec3& camera) {
    glm::vec3 rel = (world - camera) * 0.001F;
    rel.y += 0.2F;
    return rel;
}

TEST(CloudShadowFrame, TexelsProjectToTheirOwnCentres) {
    const r::CloudShadowFrame f =
        r::CloudShadowFrame::make(glm::normalize(glm::vec3(0.4F, 0.7F, -0.3F)),
                                  glm::vec3(1234.0F, 20.0F, -876.0F));
    const r::CloudShadowProjection p = f.projection();
    for (std::uint32_t y : {0U, 100U, 511U}) {
        for (std::uint32_t x : {0U, 257U, 511U}) {
            const glm::vec3 at = f.texel_point(x, y);
            EXPECT_NEAR(at.y, f.camera.y, 1e-2F); // at the camera's height
            const glm::vec2 uv = p.uv(at);
            EXPECT_NEAR(uv.x * r::cloud_shadow_resolution, static_cast<float>(x) + 0.5F, 1e-2F);
            EXPECT_NEAR(uv.y * r::cloud_shadow_resolution, static_cast<float>(y) + 0.5F, 1e-2F);
            // Every point on the texel's line toward the sun shares it.
            const glm::vec2 up_line = p.uv(at + f.sun * 300.0F);
            EXPECT_NEAR(glm::length(up_line - uv), 0.0F, 1e-4F);
        }
    }
}

TEST(CloudShadowFrame, SnapsToTexelsAndHoldsAtLowSun) {
    const glm::vec3 sun = glm::normalize(glm::vec3(0.4F, 0.7F, -0.3F));
    const r::CloudShadowFrame a = r::CloudShadowFrame::make(sun, glm::vec3(100.0F, 0.0F, 50.0F));
    const r::CloudShadowFrame b = r::CloudShadowFrame::make(sun, glm::vec3(100.5F, 0.0F, 50.5F));
    EXPECT_EQ(a.centre, b.centre) << "less than a texel of camera motion keeps the map";
    EXPECT_FLOAT_EQ(std::fmod(std::abs(a.centre.x), a.texel_m), 0.0F);

    // Below the minimum elevation (and below the horizon) the map holds the
    // lowest sun it follows: no pop to clear sky at dusk.
    const r::CloudShadowFrame dusk = r::CloudShadowFrame::make(
        glm::normalize(glm::vec3(1.0F, 0.01F, 0.0F)), glm::vec3(0.0F));
    const r::CloudShadowFrame night = r::CloudShadowFrame::make(
        glm::normalize(glm::vec3(1.0F, -0.3F, 0.0F)), glm::vec3(0.0F));
    EXPECT_NEAR(dusk.sun.y, r::cloud_shadow_min_sun_y, 1e-6F);
    EXPECT_NEAR(glm::length(dusk.sun - night.sun), 0.0F, 1e-6F);
    // Under a full overcast a low sun is still blocked (a long path through
    // the shell), not treated as clear.
    r::CloudSettings full = overcast();
    full.coverage = 1.0F;
    const glm::vec3 ground(0.0F, 0.2F, 0.0F);
    EXPECT_LT(r::cloud_reference::shadow_transmittance(layer_of(full, dusk.sun), noise(), ground,
                                                       dusk.sun, r::cloud_shadow_steps,
                                                       k_texel_km),
              0.2F);
    EXPECT_EQ(r::cloud_reference::shadow_transmittance(
                  layer_of(r::CloudSettings{.coverage = 0.0F}, dusk.sun), noise(), ground,
                  dusk.sun, r::cloud_shadow_steps, k_texel_km),
              1.0F);
}

TEST(GpuCloudShadow, MapMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudShadowPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto gpu_noise = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(gpu_noise);
    const glm::vec3 sun = glm::normalize(glm::vec3(-0.35F, 0.6F, 0.45F));
    const glm::vec3 camera(-1500.0F, 35.0F, 2200.0F);
    const r::CloudSettings clouds = overcast();
    const r::CloudLayerGpu layer = layer_of(clouds, sun);

    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    auto map = pass->add_to_graph(graph, sun, camera, layer, *gpu_noise);
    ASSERT_OK(map);
    constexpr VkExtent2D extent{r::cloud_shadow_resolution, r::cloud_shadow_resolution};
    auto px = quat::test::render_to_host(*g, graph, map->texture, extent, 2);
    ASSERT_OK(px);

    const r::CloudShadowFrame f = r::CloudShadowFrame::make(sun, camera);
    // The reference marches the device's own baked texels (the bake is
    // tested against the CPU bake on its own, GpuCloudNoise) and filters
    // them as the device may (weights rounded to its subTexelPrecisionBits),
    // so this compares the shadow march alone.
    auto device_noise = quat::test::read_back_noise(*g, *gpu_noise);
    ASSERT_OK(device_noise);
    r::cloud_noise::Volumes& filtered = *device_noise;
    filtered.sub_texel_bits = g->device.properties().limits.subTexelPrecisionBits;
    std::vector<float> errors;
    std::vector<float> outside;
    // See the comment before the checks below.
    constexpr float k_filter_precision = 1.5F / 255.0F;
    constexpr float k_half_precision = 0.002F;
    float lo = 1.0F;
    float hi = 0.0F;
    for (std::uint32_t y = 3; y < extent.height; y += 16) {
        for (std::uint32_t x = 5; x < extent.width; x += 16) {
            std::uint16_t h = 0;
            std::memcpy(&h, px->at(x, y), sizeof(h));
            const float gpu = glm::unpackHalf1x16(h);
            const float ref = r::cloud_reference::shadow_transmittance(
                layer, filtered, rel_km(f.texel_point(x, y), camera), f.sun,
                r::cloud_shadow_steps, f.texel_m * 0.001F);
            errors.push_back(std::abs(gpu - ref));
            {
                float env = 0.0F;
                for (const float b : {k_filter_precision, -k_filter_precision}) {
                    r::cloud_noise::Volumes& v = filtered;
                    v.filter_bias = b;
                    const float alt = r::cloud_reference::shadow_transmittance(
                        layer, v, rel_km(f.texel_point(x, y), camera), f.sun, r::cloud_shadow_steps,
                        f.texel_m * 0.001F);
                    v.filter_bias = 0.0F;
                    env = std::max(env, std::abs(alt - ref));
                }
                outside.push_back(std::abs(gpu - ref) - (env + k_half_precision));
            }
            lo = std::min(lo, ref);
            hi = std::max(hi, ref);
        }
    }
    // Precision. Vulkan does not require filtered texels to keep more
    // precision than 8 bits, and lavapipe filtered the UNORM8 noise this
    // map was first built on at 8 bits (the noise is UNORM16 since #223, and
    // lavapipe's error here fell from a max of 0.21 to 0.0023; the bound
    // below still holds a device that filters at 8 bits): its
    // trilinear result is three cascaded lerps, each rounded to 1/255, so it
    // can lie up to 1.5 / 255 from the exact interpolation. (Instrumented on
    // a bad texel: the GPU returned b.r = 203/255 where the exact value is
    // 0.7926.) The density amplifies that step: base remap ~0.65, shape
    // stretch 1 / (HI - LO) ~4.35, coverage renormalisation up to
    // CLOUD_EDGE_GAIN / CLOUD_MIN_RENORM = 7.5, erosion ~1.35, so one 1/255 step moves the
    // density by up to ~0.04, and a step's optical depth (sigma dt ~8.6 per
    // unit density here) turns that into ~0.3 of tau: near-threshold texels
    // differ by up to ~0.2 in transmittance (measured max 0.21). So each
    // texel is checked against its own sensitivity: the reference re-run
    // with every filtered sample moved by +-1.5 / 255 bounds how far that
    // precision can move it, plus the R16F map's precision. Across the map,
    // the median and mean bound the agreement as a whole.
    std::sort(errors.begin(), errors.end());
    std::printf("[cloud shadow] |gpu-cpu| median %.5f, p99 %.5f, max %.5f (%u sub-texel bits)\n",
                errors[errors.size() / 2], errors[errors.size() * 99 / 100], errors.back(),
                filtered.sub_texel_bits);
    std::sort(outside.begin(), outside.end());
    std::size_t n_out = 0;
    for (const float o : outside) n_out += o > 0.0F ? 1U : 0U;
    EXPECT_EQ(n_out, 0U) << "texels outside the filter-precision envelope; worst excess "
                         << outside.back();
    EXPECT_LT(errors[errors.size() / 2], 0.002F) << "median";
    double mean = 0.0;
    for (const float e : errors) mean += e;
    EXPECT_LT(mean / static_cast<double>(errors.size()), 0.008);
    EXPECT_LT(lo, 0.5F) << "the map has shadowed texels";
    EXPECT_GT(hi, 0.9F) << "and clear ones";
}

// The detail is read at the mip level its footprint covers, through the
// noise pass's own sampler (what the shaders bind): with the detail tile
// shrunk so every sample covers 16 or more detail texels (level >= 4), the
// map matches the reference that reads those levels, and not one capped at
// level 1 (a sampler whose maxLod stops the chain there; the device's own
// mip contents are checked by GpuCloudNoise.DetailMipsAreBoxMeansOfTheLevelAbove).
TEST(GpuCloudShadow, DistantDetailReadsItsMipLevel) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudShadowPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto gpu_noise = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(gpu_noise);
    const glm::vec3 sun = glm::normalize(glm::vec3(-0.35F, 0.6F, 0.45F));
    const glm::vec3 camera(-1500.0F, 35.0F, 2200.0F);
    const r::CloudShadowFrame f = r::CloudShadowFrame::make(sun, camera);
    r::CloudLayerGpu layer = layer_of(overcast(), sun);
    const float footprint_km = f.texel_m * 0.001F;
    // A detail texel 1/16 of the map's texel, and full erosion.
    layer.scale.y = 16.0F / (footprint_km * static_cast<float>(r::cloud_noise::k_detail_size));
    layer.medium.z = 1.0F;
    ASSERT_NEAR(r::cloud_reference::detail_lod(layer, footprint_km), 4.0F, 1e-3F);

    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    auto map = pass->add_to_graph(graph, sun, camera, layer, *gpu_noise);
    ASSERT_OK(map);
    constexpr VkExtent2D extent{r::cloud_shadow_resolution, r::cloud_shadow_resolution};
    auto px = quat::test::render_to_host(*g, graph, map->texture, extent, 2);
    ASSERT_OK(px);
    auto device_noise = quat::test::read_back_noise(*g, *gpu_noise);
    ASSERT_OK(device_noise);
    r::cloud_noise::Volumes& full = *device_noise;
    full.sub_texel_bits = g->device.properties().limits.subTexelPrecisionBits;
    r::cloud_noise::Volumes capped = full;
    capped.detail_mips.resize(1); // the chain stops at level 1

    double err = 0.0;
    double gap = 0.0;
    std::size_t n = 0;
    for (std::uint32_t y = 3; y < extent.height; y += 16) {
        for (std::uint32_t x = 5; x < extent.width; x += 16) {
            std::uint16_t h = 0;
            std::memcpy(&h, px->at(x, y), sizeof(h));
            const float gpu = glm::unpackHalf1x16(h);
            const glm::vec3 p = rel_km(f.texel_point(x, y), camera);
            const float ref = r::cloud_reference::shadow_transmittance(
                layer, full, p, f.sun, r::cloud_shadow_steps, footprint_km);
            const float lvl1 = r::cloud_reference::shadow_transmittance(
                layer, capped, p, f.sun, r::cloud_shadow_steps, footprint_km);
            err += std::abs(gpu - ref);
            gap += std::abs(ref - lvl1);
            ++n;
        }
    }
    err /= static_cast<double>(n);
    gap /= static_cast<double>(n);
    std::printf("[cloud shadow lod] mean |gpu-ref| %.5f, mean |ref-level1| %.5f\n", err, gap);
    // The levels differ enough to tell apart (the test can fail) ...
    EXPECT_GT(gap, 0.02);
    // ... and the device reads the right one, as closely as the full-
    // resolution comparison above agrees.
    EXPECT_LT(err, 0.008);
    EXPECT_LT(err, gap * 0.25);
}

} // namespace
