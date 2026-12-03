// R15.2: the radiance cache's per-probe mean radiance (gi_probe_blend.slang
// blend_ambient), the term participating media read, against its CPU
// reference (probe_ambient.hpp) on known rays (gi_synthetic_cache.hpp), and
// its toroidal storage across a scroll.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/probe_ambient.hpp"
#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/gi_synthetic_cache.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/volume_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using engine::core::Error;
using quat::test::gi::UploadTracer;

// The bound on |GPU - CPU| for one channel. Both sum the rays in the same
// order in fp32 and divide once, so they agree to a few fp32 ulps of the
// largest value involved (the lerp's two formulations differ by at most
// that: 2^-21 relative leaves 8 ulps); the GPU then stores fp16, which
// Vulkan lets an implementation round to nearest or toward zero (lavapipe
// truncates), so within one ulp of its 11-bit significand (2^-10 relative),
// and fp16's smallest subnormal step is 2^-24.
float bound(float cpu, float largest) {
    return std::ldexp(std::abs(cpu), -10) + std::ldexp(largest, -21) + std::ldexp(1.0F, -24);
}

// A deterministic value in [0, 1) from three integers.
float hash01(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    std::uint32_t h = a * 0x9E3779B1U ^ (b + 0x7F4A7C15U) * 0x85EBCA6BU ^ (c + 0x165667B1U) * 0xC2B2AE35U;
    h ^= h >> 15;
    h *= 0x2C1B3C6DU;
    h ^= h >> 12;
    return static_cast<float>(h >> 8) / 16777216.0F;
}

std::expected<std::vector<glm::vec4>, Error> run_frame(quat::test::GpuContext& g,
                                                       r::ProbeVolume& probes, UploadTracer& tracer,
                                                       const r::GiSettings& s,
                                                       const glm::vec3& centre,
                                                       std::uint32_t frame) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto view = quat::test::gi::add_synthetic_cache(graph, probes, tracer, s, centre, frame);
    if (!view) return std::unexpected(view.error());
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); });
    if (!done) return std::unexpected(done.error());
    const rhi::GpuImage* img = probes.ambient_atlas();
    if (img == nullptr) return std::unexpected(Error{"no ambient atlas"});
    return quat::test::read_rgba16f_volume(g, img->handle(), img->extent());
}

TEST(GpuGiAmbient, MatchesTheCpuReferenceOfItsRays) {
    QUAT_REQUIRE_GPU(g);
    r::GiSettings s = quat::test::gi::synthetic_gi();
    s.probes_xz = 4;
    s.probes_y = 2;
    s.cascades = 2; // the levels' rows stacked in the atlas
    std::uint32_t frame = 0;
    // Mixed rays: radiance up to 4 per channel; every 7th ray a back face;
    // probes whose lattice x is odd skip their rotated rays (as an inactive
    // probe does); one probe's rays are all back faces (buried); one traces
    // nothing on the second frame (keeps its value).
    const auto rays = [&frame](const glm::vec3& p, int level, std::uint32_t ray) {
        const auto px = static_cast<std::uint32_t>(std::lround(p.x * 8.0F) + 4096);
        const auto pz = static_cast<std::uint32_t>(std::lround(p.z * 8.0F) + 4096);
        const std::uint32_t key = px * 131U + pz * 7U + static_cast<std::uint32_t>(level) * 977U +
                                  static_cast<std::uint32_t>(std::lround(p.y * 8.0F) + 4096) * 31U;
        const bool odd = (static_cast<int>(std::lround(p.x / 2.0F)) & 1) != 0;
        if (key % 17U == 3U) return glm::vec4(1.0F, 1.0F, 1.0F, -0.3F); // buried
        if (frame == 1 && key % 17U == 5U) return glm::vec4(1.0F, 1.0F, 1.0F, quat::test::gi::k_untraced);
        if (odd && ray >= 32) return glm::vec4(0.0F, 0.0F, 0.0F, quat::test::gi::k_untraced);
        const glm::vec3 c{4.0F * hash01(key, ray, frame), 4.0F * hash01(key + 1, ray, frame),
                          4.0F * hash01(key + 2, ray, frame)};
        const float d = ray % 7U == 0 ? -0.5F : 2.0F + hash01(key, ray, 99);
        return glm::vec4(c, d);
    };
    UploadTracer tracer(*g, rays);
    auto probes = r::ProbeVolume::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(probes);
    const glm::vec3 centre{0.5F, 1.0F, -0.5F};

    std::vector<glm::vec4> previous;
    for (frame = 0; frame < 2; ++frame) {
        auto atlas = run_frame(*g, *probes, tracer, s, centre, frame);
        ASSERT_OK(atlas);
        const r::ProbeCascade& cascade = probes->cascade();
        const glm::ivec3 n = cascade.finest().counts;
        const int width = n.x * n.y;
        const float h = r::make_gpu_probe_volume(cascade, cascade, false, s, frame).blend.x;
        int checked = 0;
        for (int l = 0; l < cascade.count; ++l) {
            for (int z = 0; z < n.z; ++z) {
                for (int y = 0; y < n.y; ++y) {
                    for (int x = 0; x < n.x; ++x) {
                        const glm::ivec3 slot{x, y, z};
                        const std::uint32_t index = r::probe_linear_index(n, slot, l);
                        const glm::ivec2 t = r::probe_tile(n, slot, l);
                        const auto at = static_cast<std::size_t>(t.y * width + t.x);
                        const glm::vec4 gpu = (*atlas)[at];
                        const glm::vec4 prev = frame == 0 ? glm::vec4(0.0F) : previous[at];
                        const std::optional<glm::vec4> result =
                            r::probe_ambient_from_rays(tracer.rays_of(index));
                        const glm::vec4 want =
                            !result ? prev : r::blend_probe_ambient(prev, *result, h, frame == 0);
                        for (int c = 0; c < 4; ++c) {
                            const float largest =
                                std::max(std::abs(prev[c]), result ? std::abs((*result)[c]) : 0.0F);
                            EXPECT_NEAR(gpu[c], want[c], bound(want[c], largest))
                                << "frame " << frame << " level " << l << " slot " << x << ","
                                << y << "," << z << " channel " << c;
                        }
                        ++checked;
                    }
                }
            }
        }
        EXPECT_EQ(checked, cascade.probe_count());
        previous = std::move(*atlas);
    }
}

TEST(GpuGiAmbient, StayingProbesKeepTheirLightWhenTheVolumeScrolls) {
    QUAT_REQUIRE_GPU(g);
    const r::GiSettings s = quat::test::gi::synthetic_gi();
    // Every ray of a probe returns the same smooth function of its position,
    // so each probe's mean radiance is that function where it stands.
    const auto field = [](const glm::vec3& p) {
        return glm::vec3(0.5F + 0.02F * p.x * p.x, 0.4F + 0.05F * p.y, 1.0F + 0.03F * p.z);
    };
    UploadTracer tracer(*g, [&field](const glm::vec3& p, int, std::uint32_t) {
        return glm::vec4(field(p), quat::test::gi::k_miss);
    });
    auto probes = r::ProbeVolume::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(probes);
    const glm::vec3 c0{0.0F, 1.0F, 0.0F};
    const glm::vec3 c1 = c0 + glm::vec3(3.3F, 0.0F, -3.3F); // more than a spacing: scrolls
    auto before = run_frame(*g, *probes, tracer, s, c0, 0);
    ASSERT_OK(before);
    const r::ProbeCascade cascade0 = probes->cascade();
    auto after = run_frame(*g, *probes, tracer, s, c1, 1);
    ASSERT_OK(after);
    const r::ProbeCascade cascade1 = probes->cascade();
    ASSERT_NE(cascade0.finest().base, cascade1.finest().base);

    // Every probe of the scrolled volume holds the light where it stands:
    // the probes that stayed kept theirs (blended with the same value), the
    // ones that entered took theirs in the slots of those that left.
    const r::ProbeGrid& grid = cascade1.finest();
    const glm::ivec3 n = grid.counts;
    const int width = n.x * n.y;
    int entered = 0;
    for (int z = 0; z < n.z; ++z) {
        for (int y = 0; y < n.y; ++y) {
            for (int x = 0; x < n.x; ++x) {
                const glm::ivec3 local{x, y, z};
                const glm::ivec2 t = r::probe_tile(n, r::probe_storage(grid, local), 0);
                const glm::vec4 v = (*after)[static_cast<std::size_t>(t.y * width + t.x)];
                const glm::vec3 want = field(r::probe_position(grid, local));
                for (int c = 0; c < 3; ++c) EXPECT_NEAR(v[c], want[c], bound(want[c], want[c]));
                EXPECT_EQ(v.a, 1.0F);
                entered += r::probe_scrolled_in(grid, cascade0.finest().base, local) ? 1 : 0;
            }
        }
    }
    EXPECT_GT(entered, 0);

    // So the media lookup at a point inside both volumes reads the same
    // light before and after the scroll: no pop when the volume recentres.
    const r::GpuProbeVolume k0 = r::make_gpu_probe_volume(cascade0, cascade0, false, s, 0);
    const r::GpuProbeVolume k1 = r::make_gpu_probe_volume(cascade1, cascade0, false, s, 1);
    // Relocation is off and every ray misses: every probe sits at its
    // lattice point and sees past any point in its cell (moments 64 m).
    const std::vector<glm::vec4> data(before->size(), glm::vec4(0.0F));
    const glm::ivec2 atlas = r::probe_atlas_extent(n, k0.atlas.y, 1);
    const std::vector<glm::vec2> far(static_cast<std::size_t>(atlas.x * atlas.y),
                                     glm::vec2(64.0F, 64.0F * 64.0F));
    const r::ProbeMediaImages i0{{*before, width}, {data, width}, {far, atlas.x, atlas.y}};
    const r::ProbeMediaImages i1{{*after, width}, {data, width}, {far, atlas.x, atlas.y}};
    const glm::vec3 lo = glm::max(cascade0.finest().min_corner(), grid.min_corner()) + 2.5F;
    const glm::vec3 hi = glm::min(cascade0.finest().min_corner() + cascade0.finest().extent(),
                                  grid.min_corner() + grid.extent()) - 2.5F;
    for (float f = 0.0F; f <= 1.0F; f += 0.125F) {
        const glm::vec3 p = glm::mix(lo, hi, glm::vec3(f, 0.37F, 1.0F - f));
        const glm::vec4 a = r::probe_ambient(k0, i0, p);
        const glm::vec4 b = r::probe_ambient(k1, i1, p);
        ASSERT_EQ(a.a, 1.0F);
        ASSERT_EQ(b.a, 1.0F);
        for (int c = 0; c < 3; ++c) EXPECT_NEAR(a[c], b[c], 2.0F * bound(a[c], a[c])) << f;
    }
}

} // namespace
