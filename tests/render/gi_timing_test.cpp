// R15.2: GPU timings of the GI passes on this device, for the record
// (disabled by default: run with --gtest_also_run_disabled_tests
// --gtest_filter='GpuGiTiming.*'; the orchestrator runs it on an NVIDIA L4).
// Every frame renders the GBuffer, places and voxelises the scene, updates
// the probe volume and lights a 1920x1080 frame, timed per render-graph pass
// with the GPU profiler (timestamps). Printed per scenario and camera motion
// (still, walking at 1.4 m/s, a vehicle at 20 m/s, at 60 fps): the mean and
// 95th percentile of each GI pass over the measured frames, and the cost of
// voxelising a whole volume from scratch, which is what every scroll of a
// level cost before R15.2.2 (toroidal scrolling).

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/core/profile_names.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/gpu_profiler.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/gi_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

using namespace quat::test::gi;

constexpr VkExtent2D k_frame{1920, 1080};
constexpr int        k_warmup = 40;
constexpr int        k_measured = 120;

struct Stats {
    double mean = 0.0;
    double p95 = 0.0;
    int    frames = 0; // frames the pass ran in
};

Stats stats_of(std::vector<double> v, int frames) {
    Stats s;
    s.frames = static_cast<int>(v.size());
    if (v.empty()) return s;
    std::ranges::sort(v);
    double sum = 0.0;
    for (const double x : v) sum += x;
    // Averaged over every measured frame (a pass that runs on some frames,
    // the voxelisation, costs its share of the others), p95 over the frames
    // it ran in.
    s.mean = sum / static_cast<double>(frames);
    s.p95 = v[std::min(v.size() - 1, static_cast<std::size_t>(0.95 * static_cast<double>(v.size())))];
    return s;
}

// The GI passes and the lighting pass that reads the cache.
bool reported(std::string_view name) {
    return name.starts_with("gi_") || name == "lighting";
}

// Renders `frames` frames of `scene` with `gi` while the camera moves by
// `velocity` (m/s) at 60 fps; returns the per-pass GPU ms of the measured
// frames.
std::expected<std::map<std::string, std::vector<double>>, Error>
run(quat::test::GpuContext& g, const Scene& scene, std::span<const r::DrawItem> items,
    const r::GiSettings& gi, const glm::vec3& velocity, std::span<const r::TerrainHeightTile> terrain) {
    auto passes = make_passes(g);
    if (!passes) return std::unexpected(passes.error());
    auto profiler = rhi::GpuProfiler::create(g.device, {.frames_in_flight = 1, .max_zones = 256, .tracy = false});
    if (!profiler) return std::unexpected(profiler.error());
    if (!profiler->supported()) return std::unexpected(Error{"no GPU timestamps on this device"});
    const r::InstancedDrawList batched = r::batch_draws(items);
    r::DirectionalLightParams light;
    light.direction = {0.4F, 0.8F, 0.3F, 0.0F};
    light.color = {1.0F, 0.95F, 0.9F, 3.0F};
    light.ambient = {0.3F, 0.35F, 0.45F, 0.0F};
    r::GiLighting gl;
    gl.sun_to = glm::normalize(glm::vec3(light.direction));
    gl.sun_radiance = glm::vec3(light.color) * light.color.w;
    gl.ambient = glm::vec3(light.ambient);
    std::map<std::string, std::vector<double>> out;
    for (int f = 0; f < k_warmup + k_measured; ++f) {
        const glm::vec3 offset = velocity * (static_cast<float>(f) / 60.0F);
        const glm::mat4 view = glm::translate(scene.cam.view, -offset);
        const glm::mat4 view_proj = scene.cam.proj * view;
        const glm::vec3 eye = scene.cam.position + offset;
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = passes->mesh.add_to_graph(graph, k_frame, view_proj, items);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        const r::ProbeCascade& cascade = passes->probes.place(gi, eye);
        r::VoxelSceneInputs in;
        in.draws = &batched;
        in.terrain = terrain;
        if (auto v = passes->tracer->prepare(graph, 0, cascade, in); !v) return std::unexpected(v.error());
        auto view_gi = passes->probes.update(graph, 0, gi, *passes->tracer, gl, static_cast<std::uint32_t>(f));
        if (!view_gi) return std::unexpected(view_gi.error());
        r::LightingTuning tuning;
        tuning.gi = *view_gi;
        auto hdr = passes->lighting.add_to_graph(graph, *gbuffer, k_frame, light, glm::inverse(view_proj), eye,
                                                 {}, {}, false, {}, VK_NULL_HANDLE, VK_NULL_HANDLE, tuning);
        if (!hdr) return std::unexpected(hdr.error());
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
            profiler->begin_frame(cmd, 0, static_cast<std::uint64_t>(f));
            graph.execute(cmd, &*profiler);
            profiler->end_frame(cmd);
        });
        if (!done) return std::unexpected(done.error());
        const auto frame = profiler->collect(0);
        if (!frame || f < k_warmup) continue;
        double gi_total = 0.0;
        for (const rhi::GpuZoneResult& z : frame->zones) {
            const std::string name(engine::core::profile_name(z.id));
            if (!reported(name)) continue;
            out[name].push_back(z.ms);
            if (name != "lighting") gi_total += z.ms;
        }
        out["(GI passes together)"].push_back(gi_total);
        out["(frame)"].push_back(frame->total_ms);
    }
    return out;
}

void print_table(const char* scenario, const char* motion, const std::map<std::string, std::vector<double>>& ms) {
    std::printf("\n%s, %s (%d frames after %d warm-up, %ux%u):\n", scenario, motion, k_measured, k_warmup,
                k_frame.width, k_frame.height);
    std::printf("  %-30s %9s %9s %7s\n", "pass", "mean ms", "p95 ms", "frames");
    for (const auto& [name, v] : ms) {
        const Stats s = stats_of(v, k_measured);
        std::printf("  %-30s %9.3f %9.3f %7d\n", name.c_str(), s.mean, s.p95, s.frames);
    }
}

// A whole level-0 voxelisation from scratch (what every scroll of a level
// cost before toroidal scrolling): its gi_voxelize + gi_voxel_resolve ms.
std::expected<double, Error> full_voxelisation_ms(quat::test::GpuContext& g, const r::GiSettings& gi,
                                                  const glm::vec3& eye, std::span<const r::DrawItem> items,
                                                  std::span<const r::TerrainHeightTile> terrain) {
    auto profiler = rhi::GpuProfiler::create(g.device, {.frames_in_flight = 1, .max_zones = 64, .tracy = false});
    if (!profiler) return std::unexpected(profiler.error());
    const r::InstancedDrawList batched = r::batch_draws(items);
    std::vector<double> runs;
    for (int i = 0; i < 5; ++i) {
        auto fresh = r::VoxelTracer::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
        if (!fresh) return std::unexpected(fresh.error());
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        r::VoxelSceneInputs in;
        in.draws = &batched;
        in.terrain = terrain;
        if (auto v = (*fresh)->prepare(graph, 0, r::probe_cascade_around(gi, eye), in); !v) {
            return std::unexpected(v.error());
        }
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
            profiler->begin_frame(cmd, 0, static_cast<std::uint64_t>(i));
            graph.execute(cmd, &*profiler);
            profiler->end_frame(cmd);
        });
        if (!done) return std::unexpected(done.error());
        const auto frame = profiler->collect(0);
        if (!frame) continue;
        double ms = 0.0;
        for (const rhi::GpuZoneResult& z : frame->zones) {
            const std::string_view name = engine::core::profile_name(z.id);
            if (name == "gi_voxelize" || name == "gi_voxel_resolve") ms += z.ms;
        }
        runs.push_back(ms);
    }
    if (runs.empty()) return std::unexpected(Error{"no timed voxelisation"});
    std::ranges::sort(runs);
    return runs[runs.size() / 2];
}

void time_scenario(quat::test::GpuContext& g, const char* scenario, const Scene& scene,
                   std::span<const r::DrawItem> items, const r::GiSettings& gi,
                   std::span<const r::TerrainHeightTile> terrain) {
    const glm::vec3 ahead = glm::normalize(glm::vec3(glm::inverse(scene.cam.view) * glm::vec4(0.0F, 0.0F, -1.0F, 0.0F)));
    const glm::vec3 flat = glm::normalize(glm::vec3(ahead.x, 0.0F, ahead.z));
    for (const auto& [motion, velocity] :
         {std::pair{"still", glm::vec3(0.0F)}, std::pair{"walking 1.4 m/s", flat * 1.4F},
          std::pair{"vehicle 20 m/s", flat * 20.0F}}) {
        auto ms = run(g, scene, items, gi, velocity, terrain);
        ASSERT_OK(ms);
        print_table(scenario, motion, *ms);
    }
    auto full = full_voxelisation_ms(g, gi, scene.cam.position, items, terrain);
    ASSERT_OK(full);
    std::printf("  whole-volume voxelisation (every level, from scratch): %.3f ms\n", *full);
}

} // namespace

TEST(GpuGiTiming, DISABLED_GiPassesOnThisDevice) {
    QUAT_REQUIRE_GPU(g);
    // gi-room (assets/scenes/gi_room.json's boxes and probe settings).
    {
        auto scene = make_scene(*g,
                                {{{-30.0F, -1.0F, -30.0F}, {30.0F, 0.0F, 30.0F}, 0},
                                 {{-5.3F, 0.0F, -4.3F}, {-5.0F, 4.0F, 4.3F}, 1},
                                 {{5.0F, 0.0F, -4.3F}, {5.3F, 4.0F, 4.3F}, 2},
                                 {{-5.3F, 0.0F, -4.3F}, {5.3F, 4.0F, -4.0F}, 0},
                                 {{-5.3F, 0.0F, 4.0F}, {5.3F, 4.0F, 4.3F}, 0},
                                 {{-5.3F, 4.0F, -4.3F}, {-1.5F, 4.3F, 4.3F}, 0},
                                 {{1.5F, 4.0F, -4.3F}, {5.3F, 4.3F, 4.3F}, 0},
                                 {{-2.7F, 0.0F, -2.3F}, {-1.7F, 2.2F, -1.3F}, 0}},
                                {glm::vec3(0.8F), glm::vec3(0.7F, 0.2F, 0.17F), glm::vec3(0.24F, 0.54F, 0.25F)},
                                occ::look_at({0.0F, 1.7F, 3.2F}, {0.0F, 1.3F, -4.0F}, 78.0F, 16.0F / 9.0F));
        ASSERT_OK(scene);
        r::GiSettings gi;
        gi.enabled = true;
        gi.hysteresis = 0.9F;
        gi.probe_spacing_m = 0.75F;
        gi.probes_xz = 32;
        gi.probes_y = 16;
        gi.cascades = 1;
        gi.rays_per_probe = 256;
        const std::vector<r::DrawItem> items = scene->draws();
        time_scenario(*g, "gi-room (0.75 m probes, 32x16x32, 1 cascade, 256 rays)", *scene, items, gi, {});
        r::GiSettings defaults;
        defaults.enabled = true;
        time_scenario(*g, "gi-room geometry, default GI settings", *scene, items, defaults, {});
    }
    // Outdoors: a 200 m floor and a field of boxes (default GI settings).
    {
        std::vector<Box> boxes{{{-100.0F, -0.5F, -100.0F}, {100.0F, 0.0F, 100.0F}, 0}};
        for (int z = 0; z < 10; ++z) {
            for (int x = 0; x < 10; ++x) {
                const float h = 1.0F + static_cast<float>((x * 7 + z * 3) % 6);
                const glm::vec3 at{-60.0F + 13.1F * static_cast<float>(x), 0.0F, -60.0F + 12.7F * static_cast<float>(z)};
                boxes.push_back({at, at + glm::vec3(2.0F + static_cast<float>(x % 3), h, 2.5F), (x + z) % 3});
            }
        }
        auto scene = make_scene(*g, boxes,
                                {glm::vec3(0.5F), glm::vec3(0.7F, 0.3F, 0.2F), glm::vec3(0.3F, 0.5F, 0.3F)},
                                occ::look_at({0.0F, 1.8F, 0.0F}, {0.0F, 1.5F, -10.0F}, 70.0F, 16.0F / 9.0F));
        ASSERT_OK(scene);
        r::GiSettings gi;
        gi.enabled = true;
        const std::vector<r::DrawItem> items = scene->draws();
        time_scenario(*g, "outdoor field (default GI settings)", *scene, items, gi, {});
    }
}
