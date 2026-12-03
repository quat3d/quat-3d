// The vista exactness guard (#425): GpuTileSource compares one GPU base tile
// with the CPU's before it hands out any GPU vista tile. The contract on
// every device: either the GPU path is exact and the held tiles are released
// as GPU tiles, or every vista tile, held and later, is the CPU reference's.
// The inexact path is also forced (one probe texel changed by 1 mm), so it
// runs on exact devices too.

#include <chrono>
#include <cstdint>
#include <future>
#include <utility>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/terrain_gpu_tiles.hpp"
#include "engine/rhi/driver_info.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/world_map.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/gpu_tile_source_access.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace t = engine::terrain;
using Access = r::GpuTileSourceTestAccess;

[[nodiscard]] t::TerrainParams vista_params(glm::ivec2 tile) {
    t::TerrainParams p;
    p.synthesis = t::Synthesis::vista;
    p.erosion_model = t::ErosionModel::grid;
    p.resolution = 129;
    p.tile_size_m = 4096.0F;
    p.base_frequency = 3.0F;
    p.world_tile = tile;
    p.grid.iterations = 10;
    p.grid.relax_cycles = 1;
    p.grid.talus = 1.2F;
    p.vista.world_resolution = 129;
    p.vista.world_size_m = 32768.0F;
    p.vista.stream_power_steps = 150;
    return p;
}

// Runs frames, upkeep through `tick`, until `f` is ready (by time: the world
// builds on a worker thread while the frames stay nearly empty).
template <typename Tick>
[[nodiscard]] t::Heightmap wait(quat::test::GpuContext& g, r::GpuTileSource& src,
                                std::future<t::Heightmap>& f, Tick tick) {
    using namespace std::chrono_literals;
    const auto deadline = std::chrono::steady_clock::now() + 120s;
    while (f.wait_for(0s) != std::future_status::ready &&
           std::chrono::steady_clock::now() < deadline) {
        tick();
        rhi::RenderGraph graph;
        src.add_to_graph(graph);
        EXPECT_OK(graph.compile());
        EXPECT_OK(quat::test::submit_and_wait(g.device,
                                              [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
    }
    if (f.wait_for(0s) != std::future_status::ready) {
        ADD_FAILURE() << "the GPU tile source did not deliver within 120 s";
        src.abandon();
    }
    return f.get();
}

} // namespace

TEST(GpuTerrainVistaGuard, ExactDeviceReleasesTheHeldGpuTiles) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    auto created = r::GpuTileSource::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(created);
    r::GpuTileSource& src = **created;
    const t::TerrainParams p = vista_params({0, 0});
    ASSERT_TRUE(src.supports(p));
    std::future<t::Heightmap> f = src.generate(p, {});
    const t::Heightmap tile = wait(*g, src, f, [&] { src.tick(); });
    ASSERT_TRUE(tile.valid());
    if (!src.gpu_vista_enabled()) {
        // The guard found this device inexact: the user-visible contract
        // still holds (the CPU reference's tile), the GPU path is not used.
        EXPECT_EQ(tile.gpu_tile, 0U);
        EXPECT_EQ(tile.heights, t::generate(p).heights);
        ASSERT_EQ(rhi::query_driver_info(g->device.physical_device()).driver_id,
                  VK_DRIVER_ID_MOLTENVK)
            << "vista is exact on every device but MoltenVK (#448)";
        GTEST_SKIP() << "the vista base differs from the CPU on MoltenVK (#448); the guard "
                        "delivered the CPU tile";
    }
    EXPECT_TRUE(Access::vista_verified(src));
    EXPECT_TRUE(src.gpu_vista_enabled());
    EXPECT_NE(tile.gpu_tile, 0U) << "the held tile is delivered as the GPU's";
    EXPECT_TRUE(src.take_image(tile.gpu_tile).has_value());
}

TEST(GpuTerrainVistaGuard, InexactDeviceGeneratesVistaOnTheCpu) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    auto created = r::GpuTileSource::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(created);
    r::GpuTileSource& src = **created;
    const t::TerrainParams p = vista_params({0, 0});
    std::future<t::Heightmap> f = src.generate(p, {});
    const t::Heightmap held = wait(*g, src, f, [&] { Access::tick_with_inexact_vista_probe(src); });
    ASSERT_TRUE(held.valid());
    EXPECT_FALSE(src.gpu_vista_enabled());
    EXPECT_EQ(held.gpu_tile, 0U) << "a tile held during the check is regenerated on the CPU";
    const t::Heightmap cpu = t::generate(p);
    EXPECT_EQ(held.heights, cpu.heights);

    // Later requests skip the GPU altogether.
    const t::TerrainParams q = vista_params({1, 0});
    std::future<t::Heightmap> later = src.generate(q, {});
    const t::Heightmap next = wait(*g, src, later, [&] { src.tick(); });
    ASSERT_TRUE(next.valid());
    EXPECT_EQ(next.gpu_tile, 0U);
    EXPECT_EQ(next.heights, t::generate(q).heights);
}

// #444: a verdict holds for the shape it probed. A request with another
// shape (here gullies 0 -> 0.5, which runs the gully sincos / rsqrt paths
// the first probe never did) is probed again, and that probe's verdict
// applies; a request with the same shape is not.
TEST(GpuTerrainVistaGuard, ANewShapeIsCheckedAgain) {
    QUAT_REQUIRE_GPU(g);
    t::clear_world_map_cache();
    auto created = r::GpuTileSource::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(created);
    r::GpuTileSource& src = **created;
    t::TerrainParams p = vista_params({0, 0});
    p.vista.gullies = 0.0F;
    std::future<t::Heightmap> f = src.generate(p, {});
    EXPECT_TRUE(Access::vista_probing(src));
    const t::Heightmap first = wait(*g, src, f, [&] { src.tick(); });
    ASSERT_TRUE(first.valid());
    if (!src.gpu_vista_enabled()) {
        ASSERT_EQ(rhi::query_driver_info(g->device.physical_device()).driver_id,
                  VK_DRIVER_ID_MOLTENVK)
            << "vista is exact on every device but MoltenVK (#448)";
        GTEST_SKIP() << "the vista base differs from the CPU on MoltenVK (#448)";
    }
    ASSERT_TRUE(Access::vista_verified(src));

    // The same shape elsewhere: no new probe.
    t::TerrainParams beside = p;
    beside.world_tile = {0, 1};
    std::future<t::Heightmap> same = src.generate(beside, {});
    EXPECT_FALSE(Access::vista_probing(src)) << "the same shape was probed again";
    const t::Heightmap second = wait(*g, src, same, [&] { src.tick(); });
    ASSERT_TRUE(second.valid());
    EXPECT_NE(second.gpu_tile, 0U);

    // Another shape: probed again, and (made inexact) that verdict applies.
    t::TerrainParams q = p;
    q.world_tile = {1, 0};
    q.vista.gullies = 0.5F;
    std::future<t::Heightmap> other = src.generate(q, {});
    EXPECT_TRUE(Access::vista_probing(src)) << "a new shape was not checked";
    const t::Heightmap third =
        wait(*g, src, other, [&] { Access::tick_with_inexact_vista_probe(src); });
    ASSERT_TRUE(third.valid());
    EXPECT_FALSE(src.gpu_vista_enabled());
    EXPECT_EQ(third.gpu_tile, 0U);
    EXPECT_EQ(third.heights, t::generate(q).heights);
}

// #474 review: a shape requested while another shape's probe runs is probed
// too, whether its tiles land during that probe (held) or after it concluded
// exact (a slow GPU queue). Its probe is made inexact here, so its tile must
// be the CPU's: delivered as the GPU's, it would be an unprobed shape's tile.
TEST(GpuTerrainVistaGuard, AShapeRequestedDuringAProbeIsProbedToo) {
    QUAT_REQUIRE_GPU(g);
    for (const bool late : {false, true}) {
        SCOPED_TRACE(late ? "its tiles land after the first probe" : "its tiles land during it");
        t::clear_world_map_cache();
        auto created = r::GpuTileSource::create(g->device, g->allocator, g->cache, g->shader_dir);
        ASSERT_OK(created);
        r::GpuTileSource& src = **created;
        t::TerrainParams p = vista_params({0, 0});
        p.vista.gullies = 0.0F; // exact on every device we know, MoltenVK included (#448)
        t::TerrainParams q = p;
        q.world_tile = {1, 0};
        q.vista.gullies = 0.5F;
        std::future<t::Heightmap> fp = src.generate(p, {});
        const std::uint64_t first = Access::vista_probe_id(src);
        ASSERT_NE(first, 0U);
        std::future<t::Heightmap> fq = src.generate(q, {});
        EXPECT_EQ(Access::vista_probe_id(src), first) << "one probe at a time";
        std::vector<r::TerrainVistaSynth::Result> stashed;
        const auto tick = [&] { Access::tick_two_shapes(src, first, late, stashed); };
        const t::Heightmap tile_q = wait(*g, src, fq, tick);
        const t::Heightmap tile_p = wait(*g, src, fp, tick);
        ASSERT_TRUE(tile_q.valid());
        ASSERT_TRUE(tile_p.valid());
        if (Access::vista_shapes_verified(src) == 0) {
            ASSERT_EQ(rhi::query_driver_info(g->device.physical_device()).driver_id,
                      VK_DRIVER_ID_MOLTENVK)
                << "the gully-free vista base is exact on every device but MoltenVK";
            GTEST_SKIP() << "the first shape's probe was inexact here (#448)";
        }
        EXPECT_EQ(tile_q.gpu_tile, 0U)
            << "a tile of a shape never probed exact went out as the GPU's";
        EXPECT_EQ(tile_q.heights, t::generate(q).heights);
        EXPECT_FALSE(src.gpu_vista_enabled());
    }
}
