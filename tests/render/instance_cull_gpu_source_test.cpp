// GPU-sourced instanced draws (R14.4): a draw whose records are written on
// the GPU, scattered in runs of another buffer (the biome arena), is culled
// exactly like the same instances uploaded with the list — its visible
// entries index that buffer, its slots and commands stay one range.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/instance_cull_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "render/instance_cull_lit.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace occ = quat::test::occlusion;
using namespace quat::test::cull; // NOLINT(google-build-using-namespace)

// Runs of a scattered layout: sizes that are not multiples of the chunk
// size, at offsets out of order, with gaps between them.
struct Placed {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
};
constexpr std::array<Placed, 4> k_runs{{{900, 100}, {130, 70}, {420, 64}, {2000, 66}}};

std::size_t differing(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    if (a.size() != b.size()) return std::max(a.size(), b.size());
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.size(); ++i) n += a[i] != b[i] ? 1 : 0;
    return n;
}

TEST(DrawBatching, GpuDrawsTakeSlotsAfterTheCpuInstances) {
    r::InstancedDrawList list;
    list.instances.resize(10);
    list.draws.push_back({.first_instance = 0, .instance_count = 10});
    list.gpu.address = 0x1000;
    list.gpu.bytes = 100 * sizeof(r::InstanceData);
    list.gpu.handle = rhi::ResourceHandle{0};
    const std::array<r::InstanceRun, 3> runs{{{50, 20}, {0, 0}, {5, 7}}};
    ASSERT_TRUE(r::append_gpu_draw(list, r::InstancedDraw{}, runs));
    const r::InstancedDraw& d = list.draws.back();
    EXPECT_EQ(d.source, r::InstanceSource::gpu);
    EXPECT_EQ(d.first_instance, 10U);
    EXPECT_EQ(d.instance_count, 27U);
    EXPECT_EQ(d.run_count, 2U); // the empty run is skipped
    EXPECT_EQ(list.slot_count(), 37U);
    EXPECT_TRUE(r::instanced_draw_in_range(list, d));
    EXPECT_FALSE(r::append_gpu_draw(list, r::InstancedDraw{}, {})); // nothing to draw
    // A run past the source's end, or no source, is out of range.
    r::InstancedDrawList bad = list;
    bad.runs[d.first_run].first = 90;
    EXPECT_FALSE(r::instanced_draw_in_range(bad, bad.draws.back()));
    bad = list;
    bad.gpu = {};
    EXPECT_FALSE(r::instanced_draw_in_range(bad, bad.draws.back()));
}

TEST(InstanceCull, ChunksTileEachRunOfAGpuDraw) {
    std::vector<r::InstanceRun> runs;
    for (const Placed& p : k_runs) runs.push_back({p.first, p.count});
    std::vector<r::CullChunkGpu> chunks;
    r::append_cull_chunks(3, 40, 300, runs, chunks);
    // 100 -> 64 + 36, 70 -> 64 + 6, 64 -> 64, 66 -> 64 + 2.
    ASSERT_EQ(chunks.size(), 7U);
    std::uint32_t local = 0;
    for (const r::CullChunkGpu& c : chunks) {
        EXPECT_EQ(c.draw, 3U);
        EXPECT_EQ(c.local, local); // the slots stay one range
        local += c.live;
    }
    EXPECT_EQ(local, 300U);
    EXPECT_EQ(chunks[1].source_first, 964U);
    EXPECT_EQ(chunks[1].live, 36U);
    EXPECT_EQ(chunks[2].source_first, 130U);
}

TEST(GpuInstanceCull, GpuSourcedRunsCullLikeTheSameListInstances) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto a = unit_box(*g, false);
    ASSERT_OK(a);
    auto b = unit_box(*g, true);
    ASSERT_OK(b);
    // The CPU list: the boxes field (two draws of 300). Its first draw's
    // instances are also copied, scattered, into a GPU buffer, and drawn a
    // second time from there.
    r::InstancedDrawList list = scatter(*a, *b, nullptr);
    const r::InstancedDraw cpu_draw = list.draws[0];
    ASSERT_EQ(cpu_draw.instance_count, 300U);
    constexpr std::uint32_t k_records = 2100;
    std::vector<r::InstanceData> records(k_records, r::make_instance_data(glm::mat4(0.0F)));
    std::map<std::uint32_t, std::uint32_t> original; // record -> CPU instance
    std::vector<r::InstanceRun> runs;
    std::uint32_t next = cpu_draw.first_instance;
    for (const Placed& p : k_runs) {
        for (std::uint32_t k = 0; k < p.count; ++k) {
            records[p.first + k] = list.instances[next];
            original[p.first + k] = next++;
        }
        runs.push_back({p.first, p.count});
    }
    auto gpu_buffer = g->allocator.create_buffer(
        records.size() * sizeof(r::InstanceData),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    ASSERT_OK(gpu_buffer);
    std::memcpy(gpu_buffer->mapped(), records.data(), records.size() * sizeof(r::InstanceData));
    ASSERT_OK(gpu_buffer->flush());

    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    list.gpu.address = rhi::buffer_device_address(g->device.handle(), *gpu_buffer);
    list.gpu.bytes = gpu_buffer->size();
    list.gpu.handle = graph.import_buffer("test_gpu_instances", gpu_buffer->handle(), gpu_buffer->size());
    r::InstancedDraw gpu_draw = cpu_draw;
    ASSERT_TRUE(r::append_gpu_draw(list, gpu_draw, runs));
    const std::uint32_t gpu_index = static_cast<std::uint32_t>(list.draws.size()) - 1;
    gpu_draw = list.draws[gpu_index];
    ASSERT_EQ(gpu_draw.first_instance, 600U);

    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 1.0F, 0.1F, 150.0F);
    const std::array<r::CullViewGpu, 2> views{r::camera_cull_view(cam.view_proj), r::keep_all_cull_view()};
    r::InstanceBuffer instances;
    auto address = instances.upload(g->device, g->allocator, list.instances);
    ASSERT_OK(address);
    auto culler = r::InstanceCuller::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(culler);
    r::InstanceCullInput in;
    in.instances = *address;
    in.views = views;
    in.camera = cam.position;
    ASSERT_OK(culler->add_to_graph(graph, list, in));
    const r::InstanceCuller::Outputs out = culler->outputs();
    ASSERT_TRUE(out.visible.valid());
    const std::size_t slots = list.slot_count();
    ASSERT_EQ(culler->instance_count(), slots);
    const std::size_t commands = culler->command_count();
    auto visible = read_back(*g, graph, out.visible, views.size() * 2 * slots * 8, "test_visible");
    ASSERT_OK(visible);
    auto cmds = read_back(*g, graph, out.commands, views.size() * commands * 20, "test_commands");
    ASSERT_OK(cmds);
    const std::size_t draw_count = list.draws.size();
    auto counts = read_back(*g, graph, out.draw_counts, views.size() * draw_count * 2 * 4, "test_counts");
    ASSERT_OK(counts);
    ASSERT_OK(run(*g, graph));
    const std::vector<std::uint32_t> vis = host_u32(*visible, views.size() * 2 * slots * 2);
    const std::vector<std::uint32_t> cmd = host_u32(*cmds, views.size() * commands * 5);
    const std::vector<std::uint32_t> cnt = host_u32(*counts, views.size() * draw_count * 2);

    // Draws 0 and 2 have one submesh: their solid command's instance count.
    const auto kept = [&](std::size_t v, std::uint32_t draw, std::uint32_t first_command) {
        if (cnt[(v * draw_count + draw) * 2] == 0U) return 0U;
        return cmd[(v * commands + first_command) * 5 + 1];
    };
    const std::uint32_t gpu_first_command = 2 + 4; // after draw 0 (1 x 2) and draw 1 (2 x 2)
    for (std::size_t v = 0; v < views.size(); ++v) {
        const std::uint32_t n_cpu = kept(v, 0, 0);
        const std::uint32_t n_gpu = kept(v, gpu_index, gpu_first_command);
        ASSERT_EQ(n_cpu, n_gpu) << "view " << v;
        std::vector<std::uint32_t> from_cpu;
        std::vector<std::uint32_t> from_gpu;
        for (std::uint32_t k = 0; k < n_cpu; ++k) {
            from_cpu.push_back(vis[(v * 2 * slots + 2 * cpu_draw.first_instance + k) * 2]);
            const std::uint32_t record = vis[(v * 2 * slots + 2 * gpu_draw.first_instance + k) * 2];
            ASSERT_TRUE(original.contains(record)) << "entry " << k << " indexes no run: " << record;
            from_gpu.push_back(original.at(record));
        }
        // The same instances survive, in the same (slot) order.
        EXPECT_EQ(from_cpu, from_gpu) << "view " << v;
        // The GPU draw's command starts its bucket at twice its first slot.
        if (n_gpu > 0) EXPECT_EQ(cmd[(v * commands + gpu_first_command) * 5 + 4], 2 * gpu_draw.first_instance);
    }
    EXPECT_EQ(kept(1, gpu_index, gpu_first_command), 300U); // keep-all: every instance
    EXPECT_LT(kept(0, gpu_index, gpu_first_command), 300U); // the camera culls some

    // The CPU reference over the same chunks agrees on the keep-all view.
    std::vector<r::CullChunkGpu> chunks;
    r::append_cull_chunks(0, 0, 300, runs, chunks);
    r::CullDrawGpu draw;
    draw.local_sphere = {0.0F, 0.0F, 0.0F, 0.8660254F};
    draw.first_instance = 0;
    draw.instance_count = 300;
    draw.command_count = 2;
    draw.source = r::cull_source_gpu;
    const std::array<r::CullDrawGpu, 1> ref_draws{draw};
    const std::array<r::CullViewGpu, 1> keep{r::keep_all_cull_view()};
    const auto ref = r::reference_cull(keep, r::GpuCascades{}, ref_draws, {}, cam.position, nullptr, {}, {}, 0,
                                       chunks, records);
    const std::vector<std::vector<std::vector<std::uint32_t>>> ids = r::reference_visible(ref);
    ASSERT_EQ(ids[0][0].size(), 300U);
    for (const std::uint32_t record : ids[0][0]) EXPECT_TRUE(original.contains(record)) << record;
}

// The GBuffer and the shadow cascades draw a GPU-sourced draw exactly as the
// same instances from the list: the lit image is identical, byte for byte.
TEST(GpuInstanceCull, GpuSourcedDrawsLightTheSamePixels) {
    QUAT_REQUIRE_GPU(g);
    Lit lit;
    ASSERT_OK(make_lit(*g, lit));
    r::CsmSettings csm = cpu_fit_settings();
    csm.caster_min_texels = 0.0F;
    auto reference = render_lit(*g, lit, csm);
    ASSERT_OK(reference);

    // Draw 0's 300 records, scattered over a GPU buffer; the CPU draw is
    // emptied and the GPU one draws them instead.
    const r::InstancedDrawList field = scatter(lit.a, lit.b, &lit.grey);
    const r::InstancedDraw first = field.draws[0];
    std::vector<r::InstanceData> records(2100, r::make_instance_data(glm::mat4(0.0F)));
    std::vector<r::InstanceRun> runs;
    std::uint32_t next = first.first_instance;
    for (const Placed& p : k_runs) {
        for (std::uint32_t k = 0; k < p.count; ++k) records[p.first + k] = field.instances[next++];
        runs.push_back({p.first, p.count});
    }
    auto buffer = g->allocator.create_buffer(
        records.size() * sizeof(r::InstanceData),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    ASSERT_OK(buffer);
    std::memcpy(buffer->mapped(), records.data(), records.size() * sizeof(r::InstanceData));
    ASSERT_OK(buffer->flush());
    const auto to_gpu = [&](r::InstancedDrawList& list, rhi::RenderGraph& graph) {
        list.gpu.address = rhi::buffer_device_address(g->device.handle(), *buffer);
        list.gpu.bytes = buffer->size();
        list.gpu.handle = graph.import_buffer("test_gpu_instances", buffer->handle(), buffer->size());
        r::InstancedDraw copy = list.draws[0];
        list.draws[0].instance_count = 0; // drawn from the GPU array instead
        ASSERT_TRUE(r::append_gpu_draw(list, copy, runs));
    };
    auto from_gpu = render_lit(*g, lit, csm, nullptr, to_gpu);
    ASSERT_OK(from_gpu);
    EXPECT_EQ(differing(reference->bytes, from_gpu->bytes), 0U);
    // The draw really is in the image: without it, pixels change.
    const auto dropped = [&](r::InstancedDrawList& list, rhi::RenderGraph&) { list.draws[0].instance_count = 0; };
    auto without = render_lit(*g, lit, csm, nullptr, dropped);
    ASSERT_OK(without);
    EXPECT_GT(differing(reference->bytes, without->bytes), 1000U);
}

} // namespace
