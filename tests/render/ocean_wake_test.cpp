// The interaction foam map on the GPU (ROADMAP R16.3): frame by frame, with
// the window moving and hulls stamping and decaying (several hulls at once,
// overlapping, across tile borders and off the window), the GPU map matches
// the CPU reference (engine::water::wake_foam_update); with nothing left to
// keep the pass stops dispatching, the next stamp starts from a cleared
// map, and reset() drops the map at once.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/ocean_wake_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/water/wake_foam.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace w = engine::water;

constexpr std::uint32_t k_n = 64;

w::WakeStamps hull(glm::vec2 a, glm::vec2 b, float half_width, float intensity) {
    w::WakeStamps s;
    // A hull's waterline as a few segments, like the buoyancy runtime's.
    const w::WakeSegment segs[] = {{a, b, half_width, intensity},
                                   {b, b + glm::vec2(0.3F, 1.1F), half_width, intensity * 0.8F},
                                   {a, a, half_width * 1.5F, intensity * 0.5F}};
    w::add_wake_body(s, segs);
    return s;
}

// Several hulls: overlapping bounds, segment ranges not starting at 0, one
// across the window's edge and one off it (k_n = 64 texels: 16 m).
w::WakeStamps fleet() {
    w::WakeStamps s;
    const auto add = [&](std::initializer_list<w::WakeSegment> segs) {
        w::add_wake_body(s, std::span(segs.begin(), segs.size()));
    };
    add({{glm::vec2(-2.0F, -1.0F), glm::vec2(1.0F, 0.5F), 0.8F, 0.9F},
         {glm::vec2(1.0F, 0.5F), glm::vec2(1.5F, 2.0F), 0.6F, 0.7F}});
    add({{glm::vec2(0.0F), glm::vec2(2.0F, -1.5F), 1.0F, 0.6F}});
    add({{glm::vec2(-5.0F, -6.0F), glm::vec2(-4.0F, -2.0F), 0.9F, 0.95F}});
    add({{glm::vec2(7.0F, 3.0F), glm::vec2(9.5F, 4.0F), 1.2F, 1.0F}});
    add({{glm::vec2(40.0F), glm::vec2(41.0F), 0.5F, 1.0F}});
    return s;
}

struct Step {
    glm::vec2 camera;
    float     decay;
    std::optional<w::WakeStamps> stamps;
};

// Runs one frame of the pass and reads its map back (nullopt: no dispatch).
std::optional<std::vector<float>> run_frame(quat::test::GpuContext& g, r::OceanWakePass& pass, const Step& s,
                                            glm::ivec2& origin) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    r::OceanWakeInputs in;
    in.camera_xz = s.camera;
    in.decay = s.decay;
    in.stamps = s.stamps ? &*s.stamps : nullptr;
    auto out = pass.add_to_graph(graph, in);
    EXPECT_TRUE(out.has_value()) << (out ? "" : out.error().message);
    if (!out || !out->has_value()) return std::nullopt;
    origin = (*out)->origin;
    auto host = quat::test::render_to_host(g, graph, (*out)->foam, {k_n, k_n}, 4);
    EXPECT_TRUE(host.has_value()) << (host ? "" : host.error().message);
    if (!host) return std::nullopt;
    std::vector<float> map(static_cast<std::size_t>(k_n) * k_n);
    std::memcpy(map.data(), host->bytes.data(), map.size() * sizeof(float));
    return map;
}

} // namespace

TEST(GpuOceanWake, MatchesTheCpuReferenceFrameByFrame) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::OceanWakePass::create(g->device, g->allocator, g->cache, g->shader_dir, k_n);
    ASSERT_OK(pass);
    // The camera wanders by whole and fractional texels; hulls stamp, then
    // the foam decays.
    const std::vector<Step> steps = {
        {glm::vec2(1.1F, -2.3F), 1.0F, hull(glm::vec2(2.0F, -1.0F), glm::vec2(4.5F, 0.5F), 0.75F, 1.0F)},
        {glm::vec2(1.9F, -2.3F), w::wake_foam_decay(1.0F / 60.0F, 2.5F), hull(glm::vec2(2.6F, -0.6F), glm::vec2(5.0F, 1.0F), 0.75F, 0.9F)},
        {glm::vec2(1.9F, -1.4F), w::wake_foam_decay(1.0F / 30.0F, 2.5F), std::nullopt},
        {glm::vec2(-0.7F, -1.4F), w::wake_foam_decay(0.25F, 2.5F), hull(glm::vec2(-3.0F, 2.0F), glm::vec2(-1.0F, 2.5F), 0.5F, 0.6F)},
        {glm::vec2(0.4F, -1.0F), w::wake_foam_decay(1.0F / 60.0F, 2.5F), fleet()},
        {glm::vec2(1.3F, -0.2F), w::wake_foam_decay(1.0F / 60.0F, 2.5F), fleet()},
    };
    std::vector<float> cpu(static_cast<std::size_t>(k_n) * k_n, 0.0F);
    std::vector<float> next(cpu.size(), 0.0F);
    glm::ivec2 cpu_origin(0);
    bool first = true;
    for (std::size_t f = 0; f < steps.size(); ++f) {
        glm::ivec2 gpu_origin(0);
        const auto gpu = run_frame(*g, *pass, steps[f], gpu_origin);
        ASSERT_TRUE(gpu.has_value()) << "frame " << f;
        const glm::ivec2 origin = w::wake_foam_origin(steps[f].camera, k_n);
        ASSERT_EQ(gpu_origin, origin) << "frame " << f;
        const w::WakeStamps none;
        w::wake_foam_update(first ? std::vector<float>{} : cpu, cpu_origin, next, origin, k_n, steps[f].decay,
                            steps[f].stamps ? *steps[f].stamps : none);
        std::swap(cpu, next);
        cpu_origin = origin;
        first = false;
        float worst = 0.0F;
        float peak = 0.0F;
        for (std::size_t k = 0; k < cpu.size(); ++k) {
            worst = std::max(worst, std::abs((*gpu)[k] - cpu[k]));
            peak = std::max(peak, cpu[k]);
        }
        EXPECT_GT(peak, 0.3F) << "frame " << f; // something to compare
        EXPECT_LT(worst, 1e-5F) << "frame " << f;
    }
}

TEST(GpuOceanWake, StopsWhenEmptyAndRestartsCleared) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::OceanWakePass::create(g->device, g->allocator, g->cache, g->shader_dir, k_n);
    ASSERT_OK(pass);
    glm::ivec2 origin(0);
    // Nothing yet: no dispatch.
    EXPECT_FALSE(run_frame(*g, *pass, {glm::vec2(0.0F), 0.5F, std::nullopt}, origin).has_value());
    // A stamp, then decay until every texel is under 1/1024: the pass stops.
    ASSERT_TRUE(run_frame(*g, *pass, {glm::vec2(0.0F), 1.0F, hull(glm::vec2(1.0F), glm::vec2(2.0F), 0.75F, 1.0F)},
                          origin)
                    .has_value());
    int frames = 0;
    while (run_frame(*g, *pass, {glm::vec2(0.0F), 0.3F, std::nullopt}, origin).has_value()) {
        ASSERT_LT(++frames, 10);
    }
    EXPECT_EQ(frames, 5); // 0.3^6 < 1/1024 <= 0.3^5
    // A new stamp elsewhere: the old foam is gone, not resurrected.
    const auto restarted =
        run_frame(*g, *pass, {glm::vec2(0.0F), 1.0F, hull(glm::vec2(-5.0F), glm::vec2(-4.0F), 0.5F, 1.0F)}, origin);
    ASSERT_TRUE(restarted.has_value());
    const w::WakeStamps fresh = hull(glm::vec2(-5.0F), glm::vec2(-4.0F), 0.5F, 1.0F);
    std::vector<float> want(static_cast<std::size_t>(k_n) * k_n, 0.0F);
    w::wake_foam_update({}, origin, want, origin, k_n, 1.0F, fresh);
    float worst = 0.0F;
    for (std::size_t k = 0; k < want.size(); ++k) worst = std::max(worst, std::abs((*restarted)[k] - want[k]));
    EXPECT_LT(worst, 1e-5F);
}

TEST(GpuOceanWake, ResetDropsTheMapAtOnce) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::OceanWakePass::create(g->device, g->allocator, g->cache, g->shader_dir, k_n);
    ASSERT_OK(pass);
    glm::ivec2 origin(0);
    ASSERT_TRUE(run_frame(*g, *pass, {glm::vec2(0.0F), 1.0F, fleet()}, origin).has_value());
    // The ocean went away (or its clock jumped back): no map, even though
    // the foam had not decayed (decay 1 would keep it forever).
    pass->reset();
    EXPECT_FALSE(run_frame(*g, *pass, {glm::vec2(0.0F), 1.0F, std::nullopt}, origin).has_value());
    // The next stamp starts from a cleared map.
    const w::WakeStamps fresh = hull(glm::vec2(-5.0F), glm::vec2(-4.0F), 0.5F, 1.0F);
    const auto restarted = run_frame(*g, *pass, {glm::vec2(0.0F), 1.0F, fresh}, origin);
    ASSERT_TRUE(restarted.has_value());
    std::vector<float> want(static_cast<std::size_t>(k_n) * k_n, 0.0F);
    w::wake_foam_update({}, origin, want, origin, k_n, 1.0F, fresh);
    float worst = 0.0F;
    for (std::size_t k = 0; k < want.size(); ++k) worst = std::max(worst, std::abs((*restarted)[k] - want[k]));
    EXPECT_LT(worst, 1e-5F);
}
