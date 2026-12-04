// #495 item 5: what a lit particle's ambient lookup costs on this device.
// Prints the GPU time of the particle simulation and the draw for 16384
// particles from the profiler's timestamps: unlit, lit with no cache (the
// lookup returns at once) and lit with a radiance cache covering them (every
// lookup reads 8 probes). Lit-with-cache minus unlit is the lookup's cost:
// once per corner in the draw's vertex shader before #495, once per particle
// in the simulation after. It asserts nothing about time.
// On lavapipe (CI's device, a software rasteriser) the numbers say nothing
// about a real GPU; they are for comparing the two commits on the same
// machine, and the test is the one to run on a real GPU. Disabled by default
// (a benchmark, 3 x 15 frames of 16384 particles): run it with
// --gtest_also_run_disabled_tests --gtest_filter='GpuParticleTiming.*', as
// GpuGiTiming.

#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/core/profile_names.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/particle_pass.hpp"
#include "engine/renderer/particles.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/rhi/gpu_profiler.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/gi_synthetic_cache.hpp"
#include "render/particle_harness.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using quat::test::Camera;
using quat::test::TestEmitter;

constexpr float k_dt = 1.0F / 60.0F;
const Camera    k_cam = quat::test::look_at({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F});

[[nodiscard]] TestEmitter cloud(std::uint32_t count, r::ParticleLighting lighting) {
    TestEmitter e;
    e.settings.max_particles = count;
    e.settings.rate = 0.0F;
    e.settings.burst_count = count;
    e.settings.lifetime = {1000.0F, 1000.0F};
    e.settings.speed = {0.0F, 0.0F};
    e.settings.gravity = glm::vec3(0.0F);
    e.settings.size = {0.3F, 0.3F};
    e.settings.shape = r::ParticleShape::box;
    e.settings.box_half_extents = glm::vec3(5.0F, 3.0F, 2.0F);
    e.settings.color_keys = 1;
    e.settings.color_curve[0] = {0.0F, glm::vec4(0.5F, 0.5F, 0.5F, 1.0F)};
    e.settings.blend = r::ParticleBlend::additive;
    e.settings.lighting = lighting;
    e.world = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 0.0F, -8.0F));
    e.settings = r::sanitize(e.settings);
    return e;
}

enum class Config { unlit, lit_no_cache, lit_cache };

TEST(GpuParticleTiming, DISABLED_LitAndUnlitOnThisDevice) {
    QUAT_REQUIRE_GPU(g);
    namespace gi = quat::test::gi;
    constexpr std::uint32_t k_particles = 16384;
    constexpr int           k_warmup = 3;
    constexpr int           k_measured = 12;
    constexpr VkExtent2D    k_extent{256, 256};
    auto profiler = rhi::GpuProfiler::create(g->device, {.frames_in_flight = 1, .max_zones = 64, .tracy = false});
    ASSERT_OK(profiler);
    if (!profiler->supported()) GTEST_SKIP() << "no GPU timestamps on this device";
    // A radiance cache of constant light around the particles' box, for the
    // lit-with-cache run: 22 x 10 x 22 m around (0, 0, -8).
    const r::GiSettings cache_settings = gi::synthetic_gi();
    const glm::vec3     cache_centre{0.0F, 0.0F, -8.0F};
    for (const Config config : {Config::unlit, Config::lit_no_cache, Config::lit_cache}) {
        auto pass = r::ParticlePass::create(g->device, g->allocator, g->cache, g->transfer,
                                            g->shader_dir, 1, k_particles);
        ASSERT_OK(pass);
        auto probes = r::ProbeVolume::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
        ASSERT_OK(probes);
        gi::UploadTracer tracer(*g, gi::constant_light(glm::vec3(0.5F)));
        TestEmitter e = cloud(k_particles, config == Config::unlit ? r::ParticleLighting::unlit
                                                                   : r::ParticleLighting::lit);
        std::map<std::string, double> sum;
        for (int f = 0; f < k_warmup + k_measured; ++f) {
            rhi::TransientImagePool images(g->device, g->allocator);
            rhi::RenderGraph graph(images);
            r::ParticleTargets targets;
            if (config == Config::lit_cache) {
                auto view = gi::add_synthetic_cache(graph, *probes, tracer, cache_settings,
                                                    cache_centre, static_cast<std::uint32_t>(f));
                ASSERT_OK(view);
                targets.gi = *view;
            }
            const rhi::ResourceHandle hdr = graph.create_transient_image(
                "hdr", r::hdr_color_format, k_extent,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
            const rhi::ResourceHandle depth = graph.create_transient_image(
                "depth", r::gbuffer_depth_format, k_extent,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT);
            (void)graph.add_pass("clear", rhi::PassType::transfer)
                .writes(hdr, rhi::ResourceUsage::transfer_dst)
                .writes(depth, rhi::ResourceUsage::transfer_dst)
                .execute([=](rhi::PassContext& ctx) {
                    const VkClearColorValue black{{0.0F, 0.0F, 0.0F, 1.0F}};
                    const VkImageSubresourceRange color{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image,
                                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &color);
                    const VkClearDepthStencilValue d{1.0F, 0};
                    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
                    vkCmdClearDepthStencilImage(ctx.cmd(), ctx.resolve(depth).image,
                                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &d, 1, &range);
                });
            targets.depth = depth;
            targets.hdr = hdr;
            const std::vector<r::ParticleEmitterInput> inputs{e.input(k_dt)};
            auto out = (*pass).add_to_graph(graph, 0, quat::test::make_frame(inputs, k_cam, k_dt, k_extent), targets);
            ASSERT_OK(out);
            ASSERT_OK(graph.compile());
            auto done = quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
                profiler->begin_frame(cmd, 0, static_cast<std::uint64_t>(f));
                graph.execute(cmd, &*profiler);
                profiler->end_frame(cmd);
            });
            ASSERT_OK(done);
            const auto frame = profiler->collect(0);
            if (!frame || f < k_warmup) continue;
            for (const rhi::GpuZoneResult& z : frame->zones) {
                sum[std::string(engine::core::profile_name(z.id))] += z.ms;
            }
        }
        const char* label = config == Config::unlit ? "unlit        "
                            : config == Config::lit_no_cache ? "lit, no cache"
                                                             : "lit, GI cache";
        std::printf("[ particles ] %s, %u particles, %ux%u, mean of %d frames after %d warm-up "
                    "(lavapipe numbers are not representative of a real GPU):\n",
                    label, k_particles, k_extent.width, k_extent.height, k_measured, k_warmup);
        for (const char* zone : {"particle_simulate", "particles_additive"}) {
            std::printf("[ particles ]   %-20s %8.3f ms\n", zone,
                        sum[zone] / static_cast<double>(k_measured));
        }
    }
}

} // namespace
