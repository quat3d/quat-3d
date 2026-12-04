// BiomePlacePass (ROADMAP R14.4): over frames, the pass counts, reads back,
// admits and writes every (block, recipe) job around the camera, and each
// job's instances in the pool are exactly the CPU reference's placements in
// that block (biome_place_tile clipped to the block, competitors on all
// tiles), bit for bit. Also: the budget drops jobs, and moving the camera
// frees and reuses chunks without losing a placement.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/biome_place_pass.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/terrain/heightmap.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace s = engine::scene;
namespace t = engine::terrain;

constexpr std::uint32_t k_res = 129;
constexpr float         k_size = 256.0F; // 2 m texels

float ground(std::int32_t gx, std::int32_t gz) {
    const auto h = static_cast<std::uint32_t>(gx * 73856093 ^ gz * 19349663);
    const float bump = static_cast<float>((h >> 9U) % 32U) * 0.125F;
    const float ridge = static_cast<float>(std::abs(((gx - gz) % 40 + 40) % 40 - 20)) * 0.75F;
    return static_cast<float>(gz) * 0.25F + ridge + bump;
}

t::Heightmap make_tile(std::int32_t tx, std::int32_t tz, bool fields) {
    t::Heightmap m;
    m.resolution = k_res;
    m.tile_size_m = k_size;
    m.heights.resize(static_cast<std::size_t>(k_res) * k_res);
    const auto o = static_cast<std::int32_t>(k_res - 1);
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            m.heights[z * k_res + x] = ground(tx * o + static_cast<std::int32_t>(x), tz * o + static_cast<std::int32_t>(z));
        }
    }
    if (fields) {
        m.fields.resolution = k_res;
        m.fields.texels.resize(static_cast<std::size_t>(k_res) * k_res * 4);
        for (std::size_t i = 0; i < m.fields.texels.size(); ++i) {
            m.fields.texels[i] = static_cast<std::uint16_t>((i * 2654435761U) >> 16U);
        }
    }
    return m;
}

s::Biome biome() {
    s::Biome b;
    b.seed = 4;
    s::BiomeRecipe trees;
    trees.name = "trees";
    trees.density = 0.03F;
    trees.priority = 1;
    trees.clearance_m = 4.0F;
    trees.range_m = 260.0F;
    trees.slope = {.enabled = true, .min = 0.0F, .max = 40.0F, .soft = 5.0F};
    trees.scale_range = {0.9F, 1.3F};
    s::BiomeRecipe shrubs;
    shrubs.name = "shrubs";
    shrubs.density = 0.3F;
    shrubs.range_m = 150.0F;
    shrubs.flow = {.enabled = true, .min = 0.0F, .max = 0.7F, .soft = 0.2F};
    shrubs.cluster = {.scale_m = 12.0F, .strength = 0.5F};
    shrubs.align_to_normal = 0.5F;
    b.recipes = {trees, shrubs};
    return b;
}

struct Tiles {
    std::vector<t::Heightmap>       maps;
    std::vector<s::BiomeGround>     ground;
    std::vector<rhi::GpuImage>      images;
    std::vector<rhi::ImageView>     views;
    std::vector<r::BiomePlaceTile>  gpu;
};

// 2x2 tiles of 256 m around the origin; one is a vista tile with fields.
Tiles make_tiles(quat::test::GpuContext& g) {
    Tiles out;
    for (std::int32_t tz = -1; tz < 1; ++tz) {
        for (std::int32_t tx = -1; tx < 1; ++tx) out.maps.push_back(make_tile(tx, tz, tx == 0 && tz == -1));
    }
    for (std::size_t i = 0; i < out.maps.size(); ++i) {
        const t::Heightmap& m = out.maps[i];
        const glm::vec3 origin(static_cast<float>(static_cast<int>(i % 2) - 1) * k_size, 2.0F,
                               static_cast<float>(static_cast<int>(i / 2) - 1) * k_size);
        out.ground.push_back({&m, origin});
        r::BiomePlaceTile tile;
        tile.origin = origin;
        tile.size_m = m.tile_size_m;
        tile.resolution = m.resolution;
        tile.revision = 100 + i;
        auto img = rhi::upload_device_image(g.allocator, g.transfer, m.heights.data(), m.heights.size() * sizeof(float),
                                            {k_res, k_res}, VK_FORMAT_R32_SFLOAT);
        EXPECT_TRUE(img.has_value());
        auto view = rhi::create_image_view(g.device.handle(), img->handle(), VK_FORMAT_R32_SFLOAT);
        EXPECT_TRUE(view.has_value());
        tile.heights = view->handle();
        out.images.push_back(std::move(*img));
        out.views.push_back(std::move(*view));
        if (m.fields.valid()) {
            auto fimg = rhi::upload_device_image(g.allocator, g.transfer, m.fields.texels.data(),
                                                 m.fields.texels.size() * sizeof(std::uint16_t), {k_res, k_res},
                                                 VK_FORMAT_R16G16B16A16_UNORM);
            EXPECT_TRUE(fimg.has_value());
            auto fview = rhi::create_image_view(g.device.handle(), fimg->handle(), VK_FORMAT_R16G16B16A16_UNORM);
            EXPECT_TRUE(fview.has_value());
            tile.fields = fview->handle();
            out.images.push_back(std::move(*fimg));
            out.views.push_back(std::move(*fview));
        }
        out.gpu.push_back(tile);
    }
    return out;
}

bool run_frame(quat::test::GpuContext& g, r::BiomePlacePass& pass, const s::Biome& b, glm::vec3 camera,
               const Tiles& tiles) {
    if (!pass.prepare(&b, 1, camera, tiles.gpu)) return false;
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    pass.add_to_graph(graph);
    if (!graph.compile()) return false;
    return quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); }).has_value();
}

std::vector<r::BiomeInstanceGpu> read_pool(quat::test::GpuContext& g, const r::BiomePlacePass& pass) {
    const VkDeviceSize bytes = pass.instances().size();
    auto host = g.allocator.create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO,
                                          VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                              VMA_ALLOCATION_CREATE_MAPPED_BIT);
    EXPECT_TRUE(host.has_value());
    EXPECT_TRUE(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
                    VkMemoryBarrier2 mb{};
                    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
                    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
                    mb.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
                    mb.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
                    VkDependencyInfo dep{};
                    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                    dep.memoryBarrierCount = 1;
                    dep.pMemoryBarriers = &mb;
                    vkCmdPipelineBarrier2(cmd, &dep);
                    const VkBufferCopy region{0, 0, bytes};
                    vkCmdCopyBuffer(cmd, pass.instances().handle(), host->handle(), 1, &region);
                    VkMemoryBarrier2 hb{};
                    hb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
                    hb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
                    hb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                    hb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
                    hb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
                    dep.pMemoryBarriers = &hb;
                    vkCmdPipelineBarrier2(cmd, &dep);
                }).has_value());
    EXPECT_TRUE(host->invalidate_mapped().has_value());
    std::vector<r::BiomeInstanceGpu> out(bytes / sizeof(r::BiomeInstanceGpu));
    std::memcpy(out.data(), host->mapped(), bytes);
    return out;
}

using Key = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t,
                       std::uint32_t, std::uint32_t>;

std::uint32_t bits(float v) {
    std::uint32_t u = 0;
    std::memcpy(&u, &v, sizeof u);
    return u;
}

Key key_of(glm::vec3 p, float scale, glm::vec4 q) {
    return {bits(p.x), bits(p.y), bits(p.z), bits(scale), bits(q.x), bits(q.y), bits(q.z), bits(q.w)};
}

// Every placed job against the CPU reference over its block.
std::size_t compare_with_cpu(const r::BiomePlacePass& pass, const std::vector<r::BiomeInstanceGpu>& pool,
                             const s::Biome& b, const Tiles& tiles) {
    std::size_t compared = 0;
    for (const auto& [key, job] : pass.placed()) {
        SCOPED_TRACE("block (" + std::to_string(key.block.x) + ", " + std::to_string(key.block.y) + ") recipe " +
                     std::to_string(key.recipe));
        std::multiset<Key> gpu;
        for (std::uint32_t i = 0; i < job.count; ++i) {
            const r::BiomeInstanceGpu& in =
                pool[job.chunks[i / s::k_biome_chunk_instances] * s::k_biome_chunk_instances +
                     i % s::k_biome_chunk_instances];
            gpu.insert(key_of(in.position, in.scale, in.rotation));
        }
        std::multiset<Key> cpu;
        const glm::vec2 lo = s::biome_block_min(key.block);
        const s::BiomeRect block{lo, lo + glm::vec2(s::k_biome_block_m)};
        for (const s::BiomeGround& g : tiles.ground) {
            std::vector<s::BiomePlacement> out;
            (void)s::biome_place_tile(b, key.recipe, g, out, block, tiles.ground);
            for (const auto& p : out) {
                cpu.insert(key_of(p.position, p.scale, glm::vec4(p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w)));
            }
        }
        EXPECT_EQ(gpu.size(), cpu.size());
        EXPECT_TRUE(gpu == cpu) << "GPU placements differ from the CPU reference";
        compared += cpu.size();
    }
    return compared;
}

} // namespace

TEST(GpuBiomePlacePass, PlacesEveryBlockAsTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::BiomePlacePass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir,
                                          {.budget_chunks = 256, .cells_per_frame = 1U << 18U});
    ASSERT_OK(pass);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = biome();
    const glm::vec3 camera(20.0F, 0.0F, -30.0F);
    int frames = 0;
    for (; frames < 40; ++frames) {
        ASSERT_TRUE(run_frame(*g, *pass, b, camera, tiles));
        const auto& st = pass->stats();
        if (st.placed == st.jobs && st.counting == 0 && st.writing == 0 && st.jobs > 0) break;
    }
    const auto& st = pass->stats();
    std::printf("[biome pass] %u jobs placed after %d frames, %u instances, %u chunks\n", st.placed, frames,
                st.instances, st.chunks);
    EXPECT_GT(st.jobs, 10U);
    EXPECT_EQ(st.placed, st.jobs);
    EXPECT_EQ(st.dropped, 0U);
    EXPECT_GT(frames, static_cast<int>(r::biome_place_ring)); // counted, read back, then written
    const auto pool = read_pool(*g, *pass);
    EXPECT_GT(compare_with_cpu(*pass, pool, b, tiles), 2000U);

    // Moving the camera frees blocks and reuses their chunks; the jobs placed
    // there still match the reference.
    for (int f = 0; f < 40; ++f) {
        ASSERT_TRUE(run_frame(*g, *pass, b, glm::vec3(-150.0F, 0.0F, -150.0F), tiles));
        const auto& s2 = pass->stats();
        if (s2.placed == s2.jobs && s2.counting == 0 && s2.writing == 0) break;
    }
    EXPECT_EQ(pass->stats().placed, pass->stats().jobs);
    EXPECT_GT(compare_with_cpu(*pass, read_pool(*g, *pass), b, tiles), 1000U);
}

TEST(GpuBiomePlacePass, TheBudgetDropsTheFarthestJobs) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::BiomePlacePass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir,
                                          {.budget_chunks = 6, .cells_per_frame = 1U << 20U});
    ASSERT_OK(pass);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = biome();
    for (int f = 0; f < 40; ++f) ASSERT_TRUE(run_frame(*g, *pass, b, glm::vec3(0.0F), tiles));
    const auto& st = pass->stats();
    EXPECT_GT(st.dropped, 0U);
    EXPECT_LE(st.chunks, 6U);
    // The admitted jobs are a prefix of the planner's order, and placed.
    bool seen_drop = false;
    for (const s::BiomeJob& j : pass->planner().jobs()) {
        if (!j.admitted) seen_drop = true;
        if (j.admitted) {
            EXPECT_FALSE(seen_drop);
            EXPECT_TRUE(pass->placed().contains(j.key));
        }
    }
    EXPECT_GT(compare_with_cpu(*pass, read_pool(*g, *pass), b, tiles), 0U);
}
