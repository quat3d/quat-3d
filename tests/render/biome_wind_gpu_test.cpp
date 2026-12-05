// Foliage wind over GPU-sourced draws (R14.4 PR 3b): the biome arena's
// bending records get the same wind as the per-instance pass gives the same
// records uploaded from the CPU, and a bending GPU-sourced draw lights the
// same pixels as the same instances bending from the list.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/biome_arena.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/foliage_wind.hpp"
#include "engine/renderer/foliage_wind_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/weather/wind_field.hpp"
#include "render/biome_arena_fixtures.hpp"
#include "render/biome_fixtures.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "render/instance_cull_lit.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace s = engine::scene;
namespace w = engine::weather;
using namespace quat::test::biome; // NOLINT(google-build-using-namespace)

r::FoliageWindInput steady_input(float speed, float t, float dt) {
    w::WindFieldParams p;
    p.direction = {1.0F, 0.0F};
    p.speed = speed;
    return r::make_foliage_wind_input(p, p, t, t - dt);
}

// A plant of `height` rooted at the part's origin, bending and swaying.
r::FoliageWindDraw plant(float height) {
    r::FoliageWindDraw d;
    d.root = {0.0F, 0.0F, 0.0F, height};
    d.up = {0.0F, 1.0F, 0.0F, height * 0.3F};
    d.bend = {0.3F, 0.1F, 0.4F, 0.0F};
    return d;
}

std::size_t differing(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    if (a.size() != b.size()) return std::max(a.size(), b.size());
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.size(); ++i) n += a[i] != b[i] ? 1 : 0;
    return n;
}

// One frame with the wind: the draws the arena appends, and its wind
// array read back.
struct WindFrame {
    r::InstancedDrawList       list;
    std::vector<r::InstanceWind> wind;
    bool                       active = false;
};

WindFrame wind_frame(quat::test::GpuContext& g, Rig& rig, const s::Biome& b, glm::vec3 eye, const Tiles& tiles,
                     const std::vector<r::BiomeArenaRecipe>& rs, const r::FoliageWindInput& input) {
    WindFrame out;
    rig.lod.begin_frame();
    EXPECT_TRUE(rig.pass.prepare(&b, 1, eye, tiles.gpu, part_counts(rs)).has_value());
    EXPECT_TRUE(rig.arena.prepare(rig.pass, rs, k_salt, rig.lod).has_value());
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle h = rig.pass.add_to_graph(graph);
    const rhi::ResourceHandle arena = rig.arena.add_to_graph(
        graph, h, rhi::buffer_device_address(g.device.handle(), rig.pass.instances()), rig.pass.instances().size());
    auto wind = rig.arena.add_wind_to_graph(graph, arena, rs, input);
    EXPECT_TRUE(wind.has_value());
    out.active = wind.has_value() && wind->active();
    rig.arena.append_draws(arena, rs, out.list, nullptr, wind.value_or(r::GpuInstanceWind{}));
    EXPECT_TRUE(graph.compile());
    EXPECT_TRUE(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); }).has_value());
    if (out.active) out.wind = read_buffer<r::InstanceWind>(g, rig.arena.wind_pass().output_buffer());
    return out;
}

// The arena records of (recipe, part).
std::vector<std::uint32_t> records_of(const r::BiomeArena& arena, std::uint32_t recipe, std::uint32_t part) {
    std::vector<std::uint32_t> out;
    for (const auto& [key, e] : arena.entries()) {
        if (key.job.recipe != recipe || key.part != part) continue;
        for (std::uint32_t i = 0; i < e.count; ++i) {
            out.push_back(e.chunks[i / s::k_biome_chunk_instances] * s::k_biome_chunk_instances +
                          i % s::k_biome_chunk_instances);
        }
    }
    return out;
}

// Every record of (recipe, part) has the wind the per-instance pass
// (compute_main) gives the same record uploaded from the CPU, bit for bit.
// Returns the records compared.
std::size_t expect_reference_wind(quat::test::GpuContext& g, const r::BiomeArena& arena,
                                  const std::vector<r::InstanceWind>& gpu, const r::FoliageWindDraw& draw,
                                  std::uint32_t recipe, std::uint32_t part, const r::FoliageWindInput& input) {
    const std::vector<std::uint32_t> bending = records_of(arena, recipe, part);
    if (bending.empty()) return 0;
    const std::vector<r::InstanceData> records = read_buffer<r::InstanceData>(g, arena.buffer());
    r::InstancedDrawList cpu;
    for (const std::uint32_t at : bending) cpu.instances.push_back(records[at]);
    auto box = quat::test::cull::unit_box(g, false);
    EXPECT_TRUE(box.has_value());
    r::InstancedDraw d;
    d.mesh = &*box;
    d.instance_count = static_cast<std::uint32_t>(cpu.instances.size());
    d.wind = draw;
    cpu.draws.push_back(d);
    auto pass = r::FoliageWindPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    EXPECT_TRUE(pass.has_value());
    r::InstanceBuffer upload;
    auto address = upload.upload(g.device, g.allocator, cpu.instances);
    EXPECT_TRUE(address.has_value());
    {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto binding = pass->add_to_graph(graph, "reference_wind", cpu, *address, 0, input);
        EXPECT_TRUE(binding.has_value() && binding->active());
        EXPECT_TRUE(graph.compile());
        EXPECT_TRUE(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); }).has_value());
    }
    const std::vector<r::InstanceWind> want = read_buffer<r::InstanceWind>(g, pass->output_buffer());
    std::size_t mismatched = 0;
    for (std::size_t k = 0; k < bending.size(); ++k) {
        if (bending[k] >= gpu.size() || std::memcmp(&gpu[bending[k]], &want[k], sizeof(r::InstanceWind)) != 0) {
            ++mismatched;
        }
    }
    EXPECT_EQ(mismatched, 0U) << "recipe " << recipe << " part " << part << " of " << bending.size();
    EXPECT_GT(want[0].current.x, 1.0F); // the field blows at its speed
    return bending.size();
}

// The arena's wind (range_main over its runs) equals the per-instance pass
// (compute_main) over the same records uploaded from the CPU, with a part
// that does not bend between two that do (the trees' trunk, between no part
// and their crown; then the shrubs), and runs shorter than 64 (a job's
// count is rarely a multiple of it); again after the jobs are evicted and
// placed anew. Only the bending parts' draws carry a record, and their
// bounds grow by the reach.
TEST(GpuBiomeWind, ArenaWindMatchesThePerInstancePass) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    rs[0].parts[1].wind = plant(4.0F); // the trees' crowns bend; their trunks stay still
    rs[1].parts[0].wind = plant(1.0F); // the shrubs bend too
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 eye(10.0F, 0.0F, -20.0F);
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    const r::FoliageWindInput input = steady_input(9.0F, 21.5F, 0.05F);

    bool short_run = false;
    for (const auto& [key, e] : rig->arena.entries()) short_run = short_run || e.count % 64 != 0;
    EXPECT_TRUE(short_run);

    WindFrame f = wind_frame(*g, *rig, b, eye, tiles, rs, input);
    ASSERT_TRUE(f.active);
    ASSERT_EQ(rig->arena.wind_records().size(), 2U);
    ASSERT_EQ(f.list.draws.size(), 3U);
    EXPECT_EQ(f.list.draws[0].gpu_wind_draw, r::foliage_wind_none); // trunk
    EXPECT_EQ(f.list.draws[1].gpu_wind_draw, 0U);                   // crown
    EXPECT_EQ(f.list.draws[2].gpu_wind_draw, 1U);                   // shrub
    EXPECT_TRUE(f.list.gpu_wind.active());
    ASSERT_TRUE(f.list.draws[1].bounds.has_value());
    EXPECT_GT(f.list.draws[1].bounds->max.x, box->bounds.max.x);
    EXPECT_GT(expect_reference_wind(*g, rig->arena, f.wind, rs[0].parts[1].wind, 0, 1, input), 100U);
    EXPECT_GT(expect_reference_wind(*g, rig->arena, f.wind, rs[1].parts[0].wind, 1, 0, input), 100U);

    // Evicted (the camera far away), then placed anew (in other chunks).
    for (std::uint32_t i = 0; i < r::biome_place_ring + 2; ++i) {
        ASSERT_TRUE(frame(*g, *rig, &b, glm::vec3(20000.0F, 0.0F, 20000.0F), tiles, rs));
    }
    ASSERT_TRUE(rig->arena.entries().empty());
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    f = wind_frame(*g, *rig, b, eye, tiles, rs, input);
    ASSERT_TRUE(f.active);
    EXPECT_GT(expect_reference_wind(*g, rig->arena, f.wind, rs[0].parts[1].wind, 0, 1, input), 100U);
    EXPECT_GT(expect_reference_wind(*g, rig->arena, f.wind, rs[1].parts[0].wind, 1, 0, input), 100U);
}

// Over the record budget, whole parts stay still, in (recipe, part) order:
// their draws carry no record (nothing reads wind that was never written),
// and the parts within it keep theirs.
TEST(GpuBiomeWind, PartsOverTheBudgetStayStill) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    rs[0].parts[1].wind = plant(4.0F);
    rs[1].parts[0].wind = plant(1.0F);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 eye(10.0F, 0.0F, -20.0F);
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    const r::FoliageWindInput input = steady_input(9.0F, 21.5F, 0.05F);
    const auto crowns = static_cast<std::uint32_t>(records_of(rig->arena, 0, 1).size());
    ASSERT_GT(records_of(rig->arena, 1, 0).size(), 0U);

    // Room for the crowns only: the shrubs stay still.
    rig->arena.set_wind_budget(crowns);
    WindFrame f = wind_frame(*g, *rig, b, eye, tiles, rs, input);
    ASSERT_TRUE(f.active);
    ASSERT_EQ(f.list.draws.size(), 3U);
    EXPECT_EQ(f.list.draws[1].gpu_wind_draw, 0U);
    EXPECT_EQ(f.list.draws[2].gpu_wind_draw, r::foliage_wind_none);
    EXPECT_FALSE(f.list.draws[2].bounds.has_value());
    // biome.status reports it.
    EXPECT_EQ(rig->arena.stats().wind_dropped, 1U);
    EXPECT_EQ(rig->arena.stats().wind_records, crowns);
    EXPECT_GT(expect_reference_wind(*g, rig->arena, f.wind, rs[0].parts[1].wind, 0, 1, input), 100U);

    // Room for nothing: no wind at all, every draw still.
    rig->arena.set_wind_budget(crowns - 1);
    f = wind_frame(*g, *rig, b, eye, tiles, rs, input);
    EXPECT_FALSE(f.active);
    EXPECT_FALSE(f.list.gpu_wind.active());
    EXPECT_EQ(rig->arena.stats().wind_dropped, 2U);
    EXPECT_EQ(rig->arena.stats().wind_records, 0U);
    for (const r::InstancedDraw& d : f.list.draws) EXPECT_EQ(d.gpu_wind_draw, r::foliage_wind_none);
}

// A GPU-sourced draw bending with its array's wind (range_main) lights the
// same pixels, shadows included, as the same instances bending from the
// list (compute_main).
TEST(GpuBiomeWind, BendingGpuDrawsLightTheSamePixels) {
    QUAT_REQUIRE_GPU(g);
    quat::test::cull::Lit lit;
    ASSERT_OK(quat::test::cull::make_lit(*g, lit));
    const r::FoliageWindInput input = steady_input(14.0F, 37.25F, 0.05F);
    lit.mesh.set_foliage_wind(input);
    lit.shadow.set_foliage_wind(input);
    r::CsmSettings csm = quat::test::cull::cpu_fit_settings();
    csm.caster_min_texels = 0.0F;
    const r::FoliageWindDraw sway = plant(1.0F);
    // Drawn last, as the GPU draw is appended last: fragments at exactly the
    // same depth (a bent box crossing the floor) resolve in draw order.
    const auto bend_first = [&](r::InstancedDrawList& list, rhi::RenderGraph&) {
        list.draws[0].wind = sway;
        std::rotate(list.draws.begin(), list.draws.begin() + 1, list.draws.end());
    };
    auto reference = quat::test::cull::render_lit(*g, lit, csm, nullptr, bend_first);
    ASSERT_OK(reference);
    auto still = quat::test::cull::render_lit(*g, lit, csm);
    ASSERT_OK(still);
    ASSERT_GT(differing(reference->bytes, still->bytes), 500U); // the bend shows

    // Draw 0's records scattered over a GPU buffer, their wind from runs.
    const r::InstancedDrawList field = quat::test::cull::scatter(lit.a, lit.b, &lit.grey);
    const r::InstancedDraw first = field.draws[0];
    std::vector<r::InstanceData> records(1200, r::make_instance_data(glm::mat4(0.0F)));
    std::vector<r::InstanceRun> runs;
    std::vector<r::FoliageWindRun> wind_runs;
    std::uint32_t next = first.first_instance;
    for (const auto& [at, count] : std::array<std::pair<std::uint32_t, std::uint32_t>, 3>{{{700, 130}, {64, 100}, {400, 70}}}) {
        for (std::uint32_t k = 0; k < count; ++k) records[at + k] = field.instances[next++];
        runs.push_back({at, count});
        for (std::uint32_t t = 0; t < count; t += 64) wind_runs.push_back({at + t, std::min(64U, count - t), 0, 0});
    }
    auto buffer = g->allocator.create_buffer(
        records.size() * sizeof(r::InstanceData),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    ASSERT_OK(buffer);
    std::memcpy(buffer->mapped(), records.data(), records.size() * sizeof(r::InstanceData));
    ASSERT_OK(buffer->flush());
    auto wind_pass = r::FoliageWindPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(wind_pass);
    const std::array<r::FoliageWindDraw, 1> draws{sway};
    const auto to_gpu = [&](r::InstancedDrawList& list, rhi::RenderGraph& graph) {
        list.gpu.address = rhi::buffer_device_address(g->device.handle(), *buffer);
        list.gpu.bytes = buffer->size();
        list.gpu.handle = graph.import_buffer("test_gpu_instances", buffer->handle(), buffer->size());
        auto binding = wind_pass->add_runs_to_graph(graph, "test_gpu_wind", list.gpu.address, list.gpu.handle,
                                                    static_cast<std::uint32_t>(records.size()), draws, wind_runs,
                                                    input);
        ASSERT_TRUE(binding.has_value() && binding->active());
        list.gpu_wind = {binding->wind, binding->draws, binding->buffer};
        r::InstancedDraw copy = list.draws[0];
        copy.wind = sway;
        copy.gpu_wind_draw = 0;
        list.draws[0].instance_count = 0; // drawn from the GPU array instead
        ASSERT_TRUE(r::append_gpu_draw(list, copy, runs));
    };
    auto from_gpu = quat::test::cull::render_lit(*g, lit, csm, nullptr, to_gpu);
    ASSERT_OK(from_gpu);
    EXPECT_EQ(differing(reference->bytes, from_gpu->bytes), 0U);
}

} // namespace
