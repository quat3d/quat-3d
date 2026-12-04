// What the decal cluster cull costs on this device, for the record (disabled
// by default; run with --gtest_also_run_disabled_tests, ROADMAP R24.2 / #561).
// Per decal count: the wall-clock cost of the frame's cluster cull (the same
// graph with and without it, medians of several frames after a warm-up) and
// the GPU profiler's time for the decal_cluster_* passes. On lavapipe the
// "GPU" is the CPU and its timestamps are taken as the commands are
// recorded, so the zone times blur into their neighbours: the wall-clock
// difference is the number to read, and it compares two versions of the cull,
// not a real GPU.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <cstring>
#include <random>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "decal_gpu_scene.hpp"
#include "engine/core/frame_profiler.hpp"
#include "engine/renderer/decal_clusters.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/rhi/gpu_profiler.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_submit.hpp"

namespace {

using namespace quat::test::decal_scene;

const glm::mat4 k_view = glm::lookAt(glm::vec3(0.0F, 6.0F, 10.0F), glm::vec3(0.0F),
                                     glm::vec3(0.0F, 1.0F, 0.0F));
[[nodiscard]] glm::mat4 projection() {
    glm::mat4 p = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 60.0F);
    p[1][1] *= -1.0F;
    return p;
}

// Random boxes around the view, rotated and non-uniformly scaled; those
// outside the frustum are culled by the decal cull before this one runs.
[[nodiscard]] std::vector<r::DecalGpu> scattered(std::size_t n, float size, std::uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(-1.0F, 1.0F);
    std::vector<r::DecalGpu> out;
    while (out.size() < n) {
        glm::mat4 m = glm::translate(glm::mat4(1.0F), {u(rng) * 10.0F, u(rng) * 3.0F,
                                                       u(rng) * 10.0F - 2.0F});
        m = glm::rotate(m, u(rng) * 3.14159F,
                        glm::normalize(glm::vec3(u(rng), u(rng), u(rng)) +
                                       glm::vec3(0.0F, 0.0F, 1e-3F)));
        m = glm::scale(m, glm::vec3(0.2F + size * (u(rng) + 1.0F), 0.1F + size * (u(rng) + 1.0F),
                                    0.2F + size * (u(rng) + 1.0F)));
        if (auto d = r::make_decal_gpu(m, {})) out.push_back(*d);
    }
    return out;
}

} // namespace

TEST(GpuDecalClusterTiming, DISABLED_CullOnThisDevice) {
    QUAT_REQUIRE_GPU(g);
    constexpr int k_warmup = 3;
    constexpr int k_measured = 12;
    auto profiler = rhi::GpuProfiler::create(
        g->device, {.frames_in_flight = 1, .max_zones = 64, .tracy = false});
    ASSERT_OK(profiler);
    if (!profiler->supported()) GTEST_SKIP() << "no GPU timestamps on this device";
    auto rnd = Renderer::create(*g);
    ASSERT_OK(rnd);
    auto lights = r::LightCullPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(lights);

    // One frame: the floor's GBuffer, the decals, the light cull and (with
    // `cluster`) the decal cluster cull; its wall-clock time and the GPU time
    // of the decal_cluster_* zones.
    struct Sample {
        double        wall_ms = 0.0;
        double        zones_ms = 0.0;
        std::uint32_t uploaded = 0;
    };
    const auto frame = [&](std::span<const r::DecalGpu> decals, bool cluster,
                           std::uint32_t index) -> std::expected<Sample, Error> {
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        const glm::mat4 vp = projection() * k_view;
        auto gbuffer = rnd->floor_gbuffer(graph, vp);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        const r::DecalPassInputs in{.decals = decals,
                                    .textures = {},
                                    .view_proj = vp,
                                    .inv_view_proj = glm::inverse(vp),
                                    .camera = glm::vec3(glm::inverse(k_view)[3]),
                                    .extent = k_extent};
        if (auto d = rnd->decal_pass().add_to_graph(graph, *gbuffer, in); !d) {
            return std::unexpected(d.error());
        }
        auto cl = lights->add_to_graph(graph, k_view, projection(), {});
        if (!cl) return std::unexpected(cl.error());
        Sample out;
        if (cluster) {
            auto clustered = rnd->decal_pass().add_cluster_cull(graph, *cl);
            if (!clustered) return std::unexpected(clustered.error());
            out.uploaded = clustered->count;
        }
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        const auto start = std::chrono::steady_clock::now();
        auto done = quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
            profiler->begin_frame(cmd, 0, index);
            graph.execute(cmd, &*profiler);
            profiler->end_frame(cmd);
        });
        out.wall_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count();
        if (!done) return std::unexpected(done.error());
        if (const auto result = profiler->collect(0)) {
            for (const rhi::GpuZoneResult& z : result->zones) {
                const std::string name(engine::core::profile_name(z.id));
                if (name.rfind("decal_cluster_", 0) == 0) out.zones_ms += z.ms;
            }
        }
        return out;
    };

    for (const std::size_t count : {64U, 256U, 1024U}) {
        const std::vector<r::DecalGpu> decals = scattered(count, 2.0F, 17);
        std::vector<double> with;
        std::vector<double> without;
        double zones_ms = 0.0;
        std::uint32_t uploaded = 0;
        for (int f = 0; f < k_warmup + k_measured; ++f) {
            for (const bool cluster : {false, true}) {
                auto s = frame(decals, cluster, static_cast<std::uint32_t>(f));
                ASSERT_OK(s);
                if (f < k_warmup) continue;
                (cluster ? with : without).push_back(s->wall_ms);
                if (cluster) {
                    zones_ms += s->zones_ms;
                    uploaded = s->uploaded;
                }
            }
        }
        const auto median = [](std::vector<double>& v) {
            std::sort(v.begin(), v.end());
            return v[v.size() / 2];
        };
        std::printf("[ decal cluster cull ] %4zu decals (%u in the cull), %u clusters: "
                    "+%7.3f ms wall-clock over the frame without it (medians of %d), "
                    "%7.3f ms in the decal_cluster_* zones\n",
                    count, uploaded, r::cluster_count, median(with) - median(without), k_measured,
                    zones_ms / k_measured);
    }
}
