// GPU vista synthesis (R27.1): TerrainVistaSynth against the CPU reference.
//
// Accuracy contract (terrain_vista_synth.hpp, docs/terrain-synthesis.md
// "Determinism"):
//   * World: there is one solve per world, on the CPU (world_map_for); GPU
//     and CPU tiles share the same map object, so the world is identical.
//   * Tiles: the pre-erosion field bit for bit (every operation that is not
//     + - * comes from det_float, mirrored by det_float.slang, and the kernels
//     load without contraction, #392); eroded tiles within k_eroded_mean_m on
//     average and k_eroded_max_m everywhere (erode-vs-deposit branches can
//     flip on last bits) — also across a seam between a GPU and a CPU tile.
//   * Edges between GPU tiles, heights and fields, are bit-identical, and so
//     are results with and without frame slicing.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <future>
#include <map>
#include <thread>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/terrain_gpu_tiles.hpp"
#include "engine/renderer/terrain_vista_synth.hpp"
#include "engine/rhi/driver_info.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/edit_sync.hpp"
#include "engine/terrain/edits.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace t = engine::terrain;

// Metres, on 2600 m of relief (lavapipe measures 1 mm eroded maximum).
constexpr float k_eroded_mean_m = 1e-3F;
constexpr float k_eroded_max_m = 0.05F;

[[nodiscard]] t::TerrainParams params(glm::ivec2 tile = {0, 0}, std::uint32_t steps = 30) {
    t::TerrainParams p;
    p.synthesis = t::Synthesis::vista;
    p.erosion_model = t::ErosionModel::grid;
    p.resolution = 129;
    p.tile_size_m = 4096.0F;
    p.base_frequency = 3.0F;
    p.world_tile = tile;
    p.grid.iterations = steps;
    p.grid.relax_cycles = steps > 0 ? 1 : 0;
    p.grid.talus = 1.2F;
    p.vista.world_resolution = 129;
    p.vista.world_size_m = 32768.0F;
    p.vista.stream_power_steps = 150;
    return p;
}

// Metal (MoltenVK) does not reproduce the CPU vista yet (#448): GpuTileSource's
// runtime guard then generates vista tiles on the CPU (GpuTerrainVistaGuard
// asserts that contract). The tests below drive TerrainVistaSynth directly,
// past the guard, so they measure and skip there; on every other device the
// GPU must be exact.
[[nodiscard]] bool known_inexact(const quat::test::GpuContext& g) {
    return engine::rhi::query_driver_info(g.device.physical_device()).driver_id ==
           VK_DRIVER_ID_MOLTENVK;
}

[[nodiscard]] r::TerrainVistaSynth make(quat::test::GpuContext& g, std::uint64_t budget = 0) {
    auto s = r::TerrainVistaSynth::create(g.device, g.allocator, g.cache, g.shader_dir);
    EXPECT_OK(s);
    if (!s) return {};
    s->set_cell_budget(budget);
    return std::move(*s);
}

// Frames until every request is collected; results by request id.
[[nodiscard]] std::map<std::uint64_t, r::TerrainVistaSynth::Result>
run(quat::test::GpuContext& g, r::TerrainVistaSynth& synth, int* frames = nullptr) {
    std::map<std::uint64_t, r::TerrainVistaSynth::Result> out;
    int count = 0;
    // By time, not frames: the world builds on a worker thread.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    while (!synth.idle() && std::chrono::steady_clock::now() < deadline) {
        synth.tick();
        rhi::RenderGraph graph;
        EXPECT_OK(synth.add_to_graph(graph));
        EXPECT_OK(graph.compile());
        EXPECT_OK(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
        for (auto& res : synth.collect()) {
            const std::uint64_t id = res.id;
            out.emplace(id, std::move(res));
        }
        ++count;
    }
    EXPECT_TRUE(synth.idle()) << "requests still pending after 120 s";
    if (frames != nullptr) *frames = count;
    return out;
}

[[nodiscard]] t::Heightmap synthesize(quat::test::GpuContext& g, r::TerrainVistaSynth& s,
                                      const t::TerrainParams& p) {
    const std::uint64_t id = s.enqueue(p);
    EXPECT_NE(id, 0U);
    auto results = run(g, s);
    auto it = results.find(id);
    if (it == results.end()) return {};
    return std::move(it->second.heights);
}

struct Stats {
    double mean = 0.0;
    float  p99 = 0.0F;
    float  max = 0.0F;
};

[[nodiscard]] Stats compare(const std::vector<float>& a, const std::vector<float>& b) {
    Stats s;
    std::vector<float> d(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        d[i] = std::abs(a[i] - b[i]);
        s.mean += d[i];
    }
    s.mean /= static_cast<double>(std::max<std::size_t>(a.size(), 1));
    std::sort(d.begin(), d.end());
    if (!d.empty()) {
        s.p99 = d[d.size() * 99 / 100];
        s.max = d.back();
    }
    return s;
}

TEST(GpuTerrainVista, GpuTilesUseTheOneSharedCpuWorld) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    r::TerrainVistaSynth synth = make(*g);
    const t::TerrainParams p = params({0, 0}, 0);
    ASSERT_TRUE(synth.supports(p));
    const t::Heightmap tile = synthesize(*g, synth, p);
    ASSERT_TRUE(tile.valid());
    // The GPU synth took its world from the shared cache: a CPU tile gets
    // the very same map, and it is the CPU solve, bit for bit.
    const auto shared = t::cached_world_map(p.vista);
    ASSERT_TRUE(shared) << "the GPU synth did not build the world through world_map_for";
    EXPECT_EQ(t::world_map_for(p.vista), shared);
    const t::WorldMap cpu_world = t::build_world_map(p.vista);
    EXPECT_EQ(shared->height, cpu_world.height);
    EXPECT_EQ(shared->drainage, cpu_world.drainage);
    EXPECT_EQ(shared->ridge, cpu_world.ridge);
}

TEST(GpuTerrainVista, TilesTrackTheCpuReferenceOnTheSameWorld) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    r::TerrainVistaSynth synth = make(*g);
    // Un-eroded: the refinement alone.
    const t::TerrainParams base = params({0, 0}, 0);
    const t::Heightmap gpu_base = synthesize(*g, synth, base);
    ASSERT_TRUE(gpu_base.valid());
    const t::Heightmap cpu_base = t::generate(base); // samples the GPU world from the cache
    ASSERT_TRUE(cpu_base.valid());
    const Stats sb = compare(gpu_base.heights, cpu_base.heights);
    std::printf("[vista] base GPU vs CPU: mean %.2e m, max %.2e m\n", sb.mean, sb.max);
    // Bit for bit (#392): an NVIDIA L4 was 2.2 cm off with the built-in
    // sin / cos / pow and contraction, lavapipe 0.6 mm.
    std::size_t differing = 0;
    for (std::size_t i = 0; i < gpu_base.heights.size(); ++i) {
        if (gpu_base.heights[i] != cpu_base.heights[i]) ++differing;
    }
    if (differing != 0 && known_inexact(*g)) {
        GTEST_SKIP() << differing << " of " << gpu_base.heights.size()
                     << " base texels differ on MoltenVK (#448); GpuTileSource generates vista "
                        "on the CPU there";
    }
    EXPECT_EQ(differing, 0U) << "of " << gpu_base.heights.size() << " texels";

    // Eroded.
    const t::TerrainParams eroded = params({0, 0}, 30);
    const t::Heightmap gpu = synthesize(*g, synth, eroded);
    const t::Heightmap cpu = t::generate(eroded);
    ASSERT_TRUE(gpu.valid());
    ASSERT_TRUE(cpu.valid());
    const Stats se = compare(gpu.heights, cpu.heights);
    std::printf("[vista] eroded GPU vs CPU: mean %.3f m, p99 %.3f m, max %.3f m\n", se.mean, se.p99,
                se.max);
    EXPECT_LT(se.mean, k_eroded_mean_m);
    EXPECT_LT(se.max, k_eroded_max_m);
    ASSERT_TRUE(gpu.fields.valid());
    // Fields: decoded flow / wear agree on average.
    double flow = 0.0;
    for (std::int32_t z = 0; z < 129; ++z) {
        for (std::int32_t x = 0; x < 129; ++x) {
            flow += std::abs(gpu.fields.flow(x, z) - cpu.fields.flow(x, z));
        }
    }
    EXPECT_LT(flow / (129.0 * 129.0), 0.05);
}

// #392: the block and compose kernels port vista_synth.cpp (built with
// -ffp-contract=off) operation for operation, so they load without
// contraction: the NVIDIA L4 fused their multiplies into adds and put the base
// field 2.2 cm off the CPU. terrain_synth.spv stays as TerrainSynthPass loads
// it. The cache refuses a second load with other options.
TEST(GpuTerrainVista, CpuTwinKernelsLoadWithoutContraction) {
    QUAT_REQUIRE_GPU(g);
    r::TerrainVistaSynth synth = make(*g);
    for (const char* spv : {"/terrain_vista_block.spv", "/terrain_vista_compose.spv"}) {
        auto module = g->cache.load(g->shader_dir + spv, {.strict_float = true});
        ASSERT_OK(module) << spv;
        EXPECT_TRUE((*module)->strict_float) << spv;
    }
    auto synth_module = g->cache.load(g->shader_dir + "/terrain_synth.spv");
    ASSERT_OK(synth_module);
    EXPECT_FALSE((*synth_module)->strict_float);
}

TEST(GpuTerrainVista, NeighbouringGpuTilesShareBitIdenticalEdges) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    r::TerrainVistaSynth synth = make(*g);
    const std::uint64_t a = synth.enqueue(params({0, 0}));
    const std::uint64_t b = synth.enqueue(params({1, 0}));
    const std::uint64_t c = synth.enqueue(params({0, 1}));
    auto results = run(*g, synth);
    ASSERT_EQ(results.size(), 3U);
    const t::Heightmap& ta = results.at(a).heights;
    const t::Heightmap& tb = results.at(b).heights;
    const t::Heightmap& tc = results.at(c).heights;
    ASSERT_TRUE(ta.valid() && tb.valid() && tc.valid());
    for (std::int32_t i = 0; i < 129; ++i) {
        ASSERT_EQ(ta.at(128, i), tb.at(0, i)) << "east seam, row " << i;
        ASSERT_EQ(ta.at(i, 128), tc.at(i, 0)) << "south seam, column " << i;
        ASSERT_EQ(ta.fields.at(128, i), tb.fields.at(0, i)) << "east seam fields, row " << i;
    }
    // (0,0)-(1,0)-(0,1) share blocks: 4 + 2 + 2 = 8, not 12.
    EXPECT_EQ(synth.cached_blocks(), 8U);
    EXPECT_NE(results.at(a).image.handle(), static_cast<VkImage>(VK_NULL_HANDLE));
    EXPECT_NE(results.at(a).fields.handle(), static_cast<VkImage>(VK_NULL_HANDLE));
}

// A GPU tile next to a CPU tile (a CPU fallback, or physics generating its
// own copy) meets it at the seam within the eroded tolerance, whichever of
// the two asked for the world first.
TEST(GpuTerrainVista, GpuTileMeetsACpuNeighbourAtTheSeam) {
    QUAT_REQUIRE_GPU(g);
    if (known_inexact(*g)) {
        // The guard never lets a GPU tile meet a CPU one on a device whose
        // base differs; measure only where the base is exact.
        t::clear_world_map_cache();
        r::TerrainVistaSynth probe = make(*g);
        const t::Heightmap gpu_base = synthesize(*g, probe, params({0, 0}, 0));
        const t::Heightmap cpu_base = t::generate(params({0, 0}, 0));
        if (!gpu_base.valid() || gpu_base.heights != cpu_base.heights) {
            GTEST_SKIP() << "the GPU base differs from the CPU on MoltenVK (#448)";
        }
    }
    for (const bool cpu_first : {false, true}) {
        SCOPED_TRACE(cpu_first ? "CPU tile first" : "GPU tile first");
        t::clear_world_map_cache();
        r::TerrainVistaSynth synth = make(*g);
        t::Heightmap cpu;
        if (cpu_first) cpu = t::generate(params({1, 0}));
        const t::Heightmap gpu = synthesize(*g, synth, params({0, 0}));
        if (!cpu_first) cpu = t::generate(params({1, 0}));
        ASSERT_TRUE(gpu.valid());
        ASSERT_TRUE(cpu.valid());
        float worst = 0.0F;
        for (std::int32_t i = 0; i < 129; ++i) {
            worst = std::max(worst, std::abs(gpu.at(128, i) - cpu.at(0, i)));
        }
        std::printf("[vista] GPU | CPU seam: max %.2e m\n", worst);
        EXPECT_LT(worst, k_eroded_max_m);
    }
}

// Dropping a request whose world is still being solved retires the world
// without the main thread waiting — also when the synth's worker is waiting
// on another caller's build of that world (a CPU tile got there first).
TEST(GpuTerrainVista, RetiringAWorldInFlightDoesNotBlockTheFrame) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    r::TerrainVistaSynth synth = make(*g);
    t::TerrainParams p = params({0, 0});
    p.vista.world_seed += 11;
    p.vista.world_resolution = 513;
    p.vista.stream_power_steps = 1000; // seconds of CPU solve
    std::atomic<bool> stop_cpu{false};
    auto cpu = std::async(std::launch::async, [&] { return t::world_map_for(p.vista, &stop_cpu); });
    std::this_thread::sleep_for(std::chrono::milliseconds(200)); // the CPU caller builds
    const std::uint64_t id = synth.enqueue(p);
    ASSERT_NE(id, 0U);
    synth.tick();
    synth.cancel(id);
    double worst = 0.0;
    for (int frame = 0; frame < 10; ++frame) {
        const auto t0 = std::chrono::steady_clock::now();
        synth.tick();
        worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    std::printf("[vista] retiring an in-flight world: slowest tick %.1f ms\n", worst * 1e3);
    EXPECT_LT(worst, 0.1) << "tick() waited for the world solve";
    EXPECT_TRUE(synth.idle());
    stop_cpu = true;
    EXPECT_EQ(cpu.get(), nullptr);
}

TEST(GpuTerrainVista, FrameSlicingGivesTheSameBits) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    r::TerrainVistaSynth whole = make(*g);
    const t::Heightmap once = synthesize(*g, whole, params({1, 1}));
    // A fresh synth on the same (now cached) world, sliced thin.
    r::TerrainVistaSynth sliced = make(*g, 129ULL * 129ULL);
    int frames = 0;
    const std::uint64_t id = sliced.enqueue(params({1, 1}));
    auto results = run(*g, sliced, &frames);
    ASSERT_TRUE(results.count(id));
    EXPECT_GT(frames, 20) << "the budget did not slice the work";
    EXPECT_EQ(results.at(id).heights.heights, once.heights);
    EXPECT_EQ(results.at(id).heights.fields.texels, once.fields.texels);
}

// Terrain edits (#135) on GPU vista tiles: the tile source hands the tile
// over unedited (edit_revision 0: vista jobs apply no stamps) with its height
// and field images parked, and EditSync applies the stamps on the CPU — the
// same when the shape changes and the tile is synthesised again.
TEST(GpuTerrainVista, EditsApplyOnGpuVistaTilesAcrossAShapeChange) {
    using namespace std::chrono_literals;
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    auto created = r::GpuTileSource::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(created);
    r::GpuTileSource& src = **created;
    t::TerrainEditList list;
    t::TerrainStamp pad;
    pad.points = {glm::vec2(-400.0F, 300.0F)};
    pad.radius = 300.0F;
    pad.falloff = 100.0F;
    pad.op = t::StampOp::flatten;
    pad.height = 500.0F;
    ASSERT_TRUE(list.add(pad));
    src.set_edits(list.stamps(), list.revision());
    t::EditSync sync;
    (void)sync.sync(list.stamps(), list.revision(), {});

    const auto synthesize_tile = [&](const t::TerrainParams& p) {
        EXPECT_TRUE(src.supports(p));
        std::future<t::Heightmap> f = src.generate(p, {});
        // By time, not frames: the world builds on a worker thread while
        // the frames stay nearly empty.
        const auto deadline = std::chrono::steady_clock::now() + 120s;
        while (f.wait_for(0s) != std::future_status::ready &&
               std::chrono::steady_clock::now() < deadline) {
            src.tick();
            rhi::RenderGraph graph;
            src.add_to_graph(graph);
            EXPECT_OK(graph.compile());
            EXPECT_OK(quat::test::submit_and_wait(g->device,
                                                  [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
            src.tick();
        }
        if (f.wait_for(0s) != std::future_status::ready) {
            ADD_FAILURE() << "the GPU tile source did not deliver within 120 s";
            return t::Heightmap{};
        }
        return f.get();
    };
    const auto pad_height = [](const t::Heightmap& m) {
        const float cell = m.metres_per_texel();
        const auto x = static_cast<std::int32_t>(std::lround((-400.0F + 0.5F * m.tile_size_m) / cell));
        const auto z = static_cast<std::int32_t>(std::lround((300.0F + 0.5F * m.tile_size_m) / cell));
        return m.at(x, z);
    };

    t::TerrainParams p = params({0, 0}, 20);
    t::Heightmap first = synthesize_tile(p);
    ASSERT_TRUE(first.valid());
    EXPECT_EQ(first.edit_revision, 0U) << "vista jobs apply no stamps on the GPU";
    // A device the exactness guard sent to the CPU (#448) delivers CPU tiles.
    const bool gpu = src.gpu_vista_enabled();
    EXPECT_TRUE(gpu || known_inexact(*g)) << "vista fell back to the CPU on this device";
    EXPECT_EQ(first.gpu_tile != 0U, gpu);
    EXPECT_TRUE(first.fields.valid());
    EXPECT_FALSE(sync.prepare_tile({{0, 0}, &first}).empty());
    EXPECT_NEAR(pad_height(first), 500.0F, 0.01F);
    // The images left parked once the CPU took over: the field map is still
    // there for TerrainPass to adopt or replace.
    if (gpu) EXPECT_TRUE(src.take_fields(first.gpu_tile).has_value());

    p.vista.relief_m = 1800.0F; // a shape change: synthesised again
    t::Heightmap second = synthesize_tile(p);
    ASSERT_TRUE(second.valid());
    EXPECT_FALSE(sync.prepare_tile({{0, 0}, &second}).empty());
    EXPECT_EQ(second.edit_revision, list.revision());
    EXPECT_NEAR(pad_height(second), 500.0F, 0.01F);
    EXPECT_NE(second.heights, first.heights);
}

TEST(GpuTerrainVista, Timing) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    r::TerrainVistaSynth synth = make(*g);
    t::TerrainParams p = params({0, 0}, 100);
    p.resolution = 257;
    const auto t0 = std::chrono::steady_clock::now();
    const t::Heightmap m = synthesize(*g, synth, p);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    ASSERT_TRUE(m.valid());
    std::printf("[vista] GPU tile (CPU world 129^2 x 150 steps) + 4 blocks of %u^2 x 100 steps + compose "
                "257^2: %.2f s\n",
                t::vista_block_layout(257).block_resolution, s);
}

} // namespace
