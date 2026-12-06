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
#include <memory>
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
#include "render/biome_fixtures.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace s = engine::scene;
namespace t = engine::terrain;
using namespace quat::test::biome; // NOLINT(google-build-using-namespace)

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
    return read_buffer<r::BiomeInstanceGpu>(g, pass.instances());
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

// Frames as the application runs them: two in flight, each slot's command
// buffer and graph reused only after that slot's fence (frame N waits for
// frame N - 2), no wait between consecutive frames.
class Pipelined {
public:
    explicit Pipelined(quat::test::GpuContext& g) : g_(g) {
        VkCommandPoolCreateInfo pi{};
        pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pi.queueFamilyIndex = g.device.queue_families().graphics;
        ok_ = vkCreateCommandPool(g.device.handle(), &pi, nullptr, &pool_) == VK_SUCCESS;
        VkCommandBufferAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ai.commandPool = pool_;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 2;
        ok_ = ok_ && vkAllocateCommandBuffers(g.device.handle(), &ai, cmds_.data()) == VK_SUCCESS;
        for (VkFence& f : fences_) {
            VkFenceCreateInfo fi{};
            fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            ok_ = ok_ && vkCreateFence(g.device.handle(), &fi, nullptr, &f) == VK_SUCCESS;
        }
    }
    ~Pipelined() {
        (void)vkDeviceWaitIdle(g_.device.handle());
        graphs_ = {};
        pools_ = {};
        for (VkFence f : fences_) vkDestroyFence(g_.device.handle(), f, nullptr);
        vkDestroyCommandPool(g_.device.handle(), pool_, nullptr);
    }
    Pipelined(const Pipelined&) = delete;
    Pipelined& operator=(const Pipelined&) = delete;

    [[nodiscard]] bool ok() const { return ok_; }

    // One frame: waits for this slot's previous frame, prepares, and (when
    // `record`) records and submits without waiting.
    bool frame(r::BiomePlacePass& pass, const s::Biome& b, glm::vec3 camera, const Tiles& tiles, bool record) {
        const std::size_t slot = n_++ % 2;
        VkDevice dev = g_.device.handle();
        if (vkWaitForFences(dev, 1, &fences_[slot], VK_TRUE, UINT64_MAX) != VK_SUCCESS) return false;
        graphs_[slot].reset(); // the slot's last graph is done with
        pools_[slot].reset();
        if (!pass.prepare(&b, 1, camera, tiles.gpu)) return false;
        if (!record) return true; // a frame prepared but never recorded
        pools_[slot] = std::make_unique<rhi::TransientImagePool>(g_.device, g_.allocator);
        graphs_[slot] = std::make_unique<rhi::RenderGraph>(*pools_[slot]);
        pass.add_to_graph(*graphs_[slot]);
        if (!graphs_[slot]->compile()) return false;
        if (vkResetFences(dev, 1, &fences_[slot]) != VK_SUCCESS) return false;
        VkCommandBuffer cmd = cmds_[slot];
        (void)vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(cmd, &begin) != VK_SUCCESS) return false;
        graphs_[slot]->execute(cmd);
        if (vkEndCommandBuffer(cmd) != VK_SUCCESS) return false;
        VkCommandBufferSubmitInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        ci.commandBuffer = cmd;
        VkSubmitInfo2 si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        si.commandBufferInfoCount = 1;
        si.pCommandBufferInfos = &ci;
        return vkQueueSubmit2(g_.device.graphics_queue(), 1, &si, fences_[slot]) == VK_SUCCESS;
    }

    void wait_idle() { (void)vkDeviceWaitIdle(g_.device.handle()); }

private:
    quat::test::GpuContext&                               g_;
    bool                                                  ok_ = false;
    VkCommandPool                                         pool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, 2>                        cmds_{};
    std::array<VkFence, 2>                                fences_{};
    std::array<std::unique_ptr<rhi::TransientImagePool>, 2> pools_;
    std::array<std::unique_ptr<rhi::RenderGraph>, 2>      graphs_;
    std::size_t                                           n_ = 0;
};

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

// Two frames in flight, no wait between consecutive frames (the ring of
// three outlasts them), every fifth frame prepared but never recorded (its
// staged counts and writes are rolled back), and the camera moving so
// chunks are freed and reused while earlier frames still run: the pool ends
// up exactly the CPU reference.
TEST(GpuBiomePlacePass, OverlappingAndSkippedFramesStillMatchTheReference) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::BiomePlacePass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir,
                                          {.budget_chunks = 256, .cells_per_frame = 1U << 17U});
    ASSERT_OK(pass);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = biome();
    Pipelined frames(*g);
    ASSERT_TRUE(frames.ok());
    int skipped = 0;
    for (int f = 0; f < 120; ++f) {
        const float t = static_cast<float>(std::min(f, 60)) / 60.0F;
        const glm::vec3 camera = glm::mix(glm::vec3(60.0F, 0.0F, 40.0F), glm::vec3(-120.0F, 0.0F, -130.0F), t);
        const bool record = f % 5 != 4;
        skipped += record ? 0 : 1;
        ASSERT_TRUE(frames.frame(*pass, b, camera, tiles, record)) << "frame " << f;
    }
    frames.wait_idle();
    const auto& st = pass->stats();
    std::printf("[biome pass] pipelined: %u of %u jobs placed, %u instances, %d frames skipped\n", st.placed,
                st.jobs, st.instances, skipped);
    EXPECT_EQ(st.placed, st.jobs);
    EXPECT_GT(st.jobs, 10U);
    EXPECT_GT(compare_with_cpu(*pass, read_pool(*g, *pass), b, tiles), 1000U);
}

// The per-frame cap: with a cap below one job's cells, each frame dispatches
// exactly one job (the order's next), and everything still gets placed.
TEST(GpuBiomePlacePass, TheCellCapSpreadsJobsOverFrames) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::BiomePlacePass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir,
                                          {.budget_chunks = 256, .cells_per_frame = 1});
    ASSERT_OK(pass);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = biome();
    int frames = 0;
    for (; frames < 400; ++frames) {
        ASSERT_TRUE(run_frame(*g, *pass, b, glm::vec3(0.0F), tiles));
        const auto& st = pass->stats();
        EXPECT_LE(st.counting + st.writing, 1U);
        if (st.jobs > 0 && st.placed == st.jobs && st.counting + st.writing == 0) break;
    }
    EXPECT_EQ(pass->stats().placed, pass->stats().jobs);
    EXPECT_GE(frames + 1, static_cast<int>(2 * pass->stats().jobs)); // one count and one write each
    EXPECT_GT(compare_with_cpu(*pass, read_pool(*g, *pass), b, tiles), 1000U);
}
