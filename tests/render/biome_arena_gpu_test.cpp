// BiomeArena (ROADMAP R14.4 PR 3): the placed jobs' draw records. Each
// record is the CPU's InstanceData for its pool placement and model part
// (instance_matrix x the part's local matrix, normal matrix, LOD key);
// jobs that leave release their chunks and history slots, cycle after
// cycle; the slots stay put while a job stays placed; and the culler draws
// the arena's records like the CPU reference culls them.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/biome_arena.hpp"
#include "engine/renderer/biome_place_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/instance_cull_pass.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/biome_blocks.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/instanced_mesh.hpp"
#include "render/biome_fixtures.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace s = engine::scene;
namespace occ = quat::test::occlusion;
using quat::test::biome::make_tiles;
using quat::test::biome::read_buffer;
using quat::test::biome::Tiles;

constexpr std::uint64_t k_salt = 7;

// Two recipes' models: trees of two parts (a trunk scaled up, a crown
// lifted and turned), shrubs of one.
std::vector<r::BiomeArenaRecipe> recipes(const engine::asset::MeshAsset* mesh) {
    r::BiomeArenaRecipe trees;
    trees.revision = 1;
    trees.parts.push_back({mesh, nullptr, glm::scale(glm::mat4(1.0F), glm::vec3(0.4F, 3.0F, 0.4F))});
    glm::mat4 crown = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 4.0F, 0.0F));
    crown = glm::rotate(crown, 0.7F, glm::vec3(0.3F, 1.0F, 0.0F));
    trees.parts.push_back({mesh, nullptr, glm::scale(crown, glm::vec3(2.0F, 1.5F, 2.5F))});
    r::BiomeArenaRecipe shrubs;
    shrubs.revision = 2;
    shrubs.parts.push_back({mesh, nullptr, glm::mat4(1.0F)});
    return {trees, shrubs};
}

std::vector<std::uint32_t> part_counts(const std::vector<r::BiomeArenaRecipe>& rs) {
    std::vector<std::uint32_t> out;
    for (const auto& rc : rs) out.push_back(static_cast<std::uint32_t>(rc.parts.size()));
    return out;
}

struct Rig {
    r::BiomePlacePass pass;
    r::BiomeArena     arena;
    r::LodSlots       lod;
};

std::expected<Rig, engine::core::Error> make_rig(quat::test::GpuContext& g, std::uint32_t arena_chunks) {
    auto pass = r::BiomePlacePass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    auto arena = r::BiomeArena::create(g.device, g.allocator, g.cache, g.shader_dir, {.capacity_chunks = arena_chunks});
    if (!arena) return std::unexpected(arena.error());
    pass->set_arena_budget(arena_chunks);
    return Rig{std::move(*pass), std::move(*arena), {}};
}

// One frame as the application runs it (biome_runtime.cpp), waited on.
bool frame(quat::test::GpuContext& g, Rig& rig, const s::Biome* b, glm::vec3 camera, const Tiles& tiles,
           const std::vector<r::BiomeArenaRecipe>& rs) {
    rig.lod.begin_frame();
    const std::vector<std::uint32_t> parts = part_counts(rs);
    if (!rig.pass.prepare(b, 1, camera, tiles.gpu, parts)) return false;
    if (!rig.arena.prepare(rig.pass, rs, k_salt, rig.lod)) return false;
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle h = rig.pass.add_to_graph(graph);
    (void)rig.arena.add_to_graph(graph, h, rhi::buffer_device_address(g.device.handle(), rig.pass.instances()),
                                 rig.pass.instances().size());
    if (!graph.compile()) return false;
    return quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); }).has_value();
}

// Frames until every resident job is placed and every placed job expanded.
bool settle(quat::test::GpuContext& g, Rig& rig, const s::Biome& b, glm::vec3 camera, const Tiles& tiles,
            const std::vector<r::BiomeArenaRecipe>& rs) {
    for (int i = 0; i < 60; ++i) {
        if (!frame(g, rig, &b, camera, tiles, rs)) return false;
        const auto& st = rig.pass.stats();
        if (i > 4 && st.counting == 0 && st.writing == 0 && st.placed == st.jobs - st.dropped &&
            rig.arena.stats().expanding == 0 && rig.arena.stats().waiting == 0) {
            return true;
        }
    }
    return false;
}

float max_abs(const glm::mat4& a, const glm::mat4& b) {
    float m = 0.0F;
    for (int c = 0; c < 4; ++c) {
        for (int k = 0; k < 4; ++k) m = std::max(m, std::abs(a[c][k] - b[c][k]));
    }
    return m;
}

TEST(GpuBiomeArena, RecordsAreTheCpuInstanceDataOfEachPlacementAndPart) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    ASSERT_TRUE(settle(*g, *rig, b, glm::vec3(10.0F, 0.0F, -20.0F), tiles, rs));
    ASSERT_GT(rig->arena.entries().size(), 4U);

    const std::vector<r::BiomeInstanceGpu> pool = read_buffer<r::BiomeInstanceGpu>(*g, rig->pass.instances());
    const std::vector<r::InstanceData> arena = read_buffer<r::InstanceData>(*g, rig->arena.buffer());
    constexpr std::uint32_t k = s::k_biome_chunk_instances;
    std::size_t compared = 0;
    for (const auto& [key, e] : rig->arena.entries()) {
        const r::BiomePlacedJob& job = rig->pass.placed().at(key.job);
        ASSERT_EQ(e.count, job.count);
        ASSERT_NE(e.lod.tag, 0U);
        const glm::mat4& local = rs[key.job.recipe].parts[key.part].local;
        for (std::uint32_t i = 0; i < e.count; ++i) {
            const r::BiomeInstanceGpu& p = pool[job.chunks[i / k] * k + i % k];
            s::InstanceTransform t;
            t.position = p.position;
            t.rotation = glm::quat(p.rotation.w, p.rotation.x, p.rotation.y, p.rotation.z);
            t.scale = glm::vec3(p.scale);
            r::InstanceData want = r::make_instance_data(s::instance_matrix(t) * local);
            r::set_lod_key(want, e.lod.base + i, e.lod.tag);
            const r::InstanceData& got = arena[e.chunks[i / k] * k + i % k];
            // FMA contraction may differ from the CPU in the last bits.
            const float scale = 1.0F + glm::length(p.position);
            ASSERT_LE(max_abs(got.model, want.model), 2e-6F * scale) << "record " << i;
            for (int c = 0; c < 3; ++c) {
                ASSERT_LE(glm::length(glm::vec3(got.normal[c]) - glm::vec3(want.normal[c])),
                          1e-4F * (1.0F + glm::length(glm::vec3(want.normal[c]))))
                    << "record " << i << " normal column " << c;
            }
            // Handedness and the history key are exact.
            ASSERT_EQ(got.normal[0].w, want.normal[0].w);
            ASSERT_EQ(got.normal[1].w, want.normal[1].w);
            ASSERT_EQ(got.normal[2].w, want.normal[2].w);
            ++compared;
        }
    }
    EXPECT_GT(compared, 1000U);
    // Every placement of a two-part tree takes two records.
    std::uint64_t want_used = 0;
    for (const auto& [job, p] : rig->pass.placed()) want_used += std::uint64_t{p.count} * rs[job.recipe].parts.size();
    EXPECT_EQ(rig->arena.stats().used, want_used);
}

// Jobs leaving (the camera far from every tile) give back every chunk and
// history slot, and coming back expands them again: no leak over cycles.
TEST(GpuBiomeArena, EvictedJobsReleaseTheirChunksAndHistorySlots) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 home(10.0F, 0.0F, -20.0F);
    const glm::vec3 away(20000.0F, 0.0F, 20000.0F);
    std::size_t entries = 0;
    std::uint64_t used = 0;
    for (int cycle = 0; cycle < 3; ++cycle) {
        SCOPED_TRACE("cycle " + std::to_string(cycle));
        ASSERT_TRUE(settle(*g, *rig, b, home, tiles, rs));
        ASSERT_GT(rig->arena.entries().size(), 0U);
        if (cycle == 0) {
            entries = rig->arena.entries().size();
            used = rig->arena.stats().used;
        }
        // The same set every time.
        EXPECT_EQ(rig->arena.entries().size(), entries);
        EXPECT_EQ(rig->arena.stats().used, used);
        EXPECT_EQ(rig->lod.owners(), entries);
        // Away: nothing resident; after the quarantine every chunk is free
        // and, a frame later, every history range is released.
        for (std::uint32_t i = 0; i < r::biome_place_ring + 2; ++i) {
            ASSERT_TRUE(frame(*g, *rig, &b, away, tiles, rs));
        }
        EXPECT_TRUE(rig->arena.entries().empty());
        EXPECT_EQ(rig->arena.stats().chunks, 0U);
        EXPECT_EQ(rig->arena.stats().used, 0U);
        EXPECT_EQ(rig->lod.owners(), 0U);
    }
    // No biome at all empties it too.
    ASSERT_TRUE(settle(*g, *rig, b, home, tiles, rs));
    for (std::uint32_t i = 0; i < r::biome_place_ring + 2; ++i) {
        ASSERT_TRUE(frame(*g, *rig, nullptr, home, tiles, {}));
    }
    EXPECT_TRUE(rig->arena.entries().empty());
    EXPECT_EQ(rig->arena.stats().chunks, 0U);
}

// A camera moving within its blocks keeps its jobs placed: their records are
// not expanded again and their history slots stay the same, so the levels
// keep their hysteresis and crossfade. A model change re-expands its
// recipe's jobs only.
TEST(GpuBiomeArena, HistorySlotsStayPutWhileJobsStayPlaced) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 start(10.0F, 0.0F, -20.0F);
    ASSERT_TRUE(settle(*g, *rig, b, start, tiles, rs));
    const std::map<r::BiomeArena::EntryKey, r::BiomeArena::Entry> before = rig->arena.entries();
    std::size_t stayed = 0;
    for (int i = 1; i <= 6; ++i) {
        ASSERT_TRUE(frame(*g, *rig, &b, start + glm::vec3(static_cast<float>(i), 0.0F, 0.0F), tiles, rs));
        stayed = 0;
        for (const auto& [key, e] : rig->arena.entries()) {
            const auto it = before.find(key);
            if (it == before.end()) continue; // a block the camera came closer to
            EXPECT_EQ(e.lod.base, it->second.lod.base) << "frame " << i;
            EXPECT_EQ(e.lod.tag, it->second.lod.tag) << "frame " << i;
            EXPECT_EQ(e.chunks, it->second.chunks) << "frame " << i;
            ++stayed;
        }
    }
    EXPECT_GT(stayed, before.size() * 3 / 4);

    const glm::vec3 end = start + glm::vec3(6.0F, 0.0F, 0.0F);
    ASSERT_TRUE(settle(*g, *rig, b, end, tiles, rs));
    const std::map<r::BiomeArena::EntryKey, r::BiomeArena::Entry> settled = rig->arena.entries();
    std::vector<r::BiomeArenaRecipe> changed = rs;
    changed[1].revision = 99;
    ASSERT_TRUE(frame(*g, *rig, &b, end, tiles, changed));
    std::size_t redone = 0;
    for (const auto& [key, e] : rig->arena.entries()) {
        const auto it = settled.find(key);
        if (it == settled.end()) continue;
        if (key.job.recipe == 1) {
            EXPECT_NE(e.chunks, it->second.chunks); // expanded anew (the old chunks are in quarantine)
            EXPECT_EQ(e.lod.base, it->second.lod.base); // same job and count: same slots
            ++redone;
        } else {
            EXPECT_EQ(e.chunks, it->second.chunks);
        }
    }
    EXPECT_GT(redone, 0U);
}

// The arena budget is the planner's too: a small arena admits fewer jobs,
// drops the rest, and never runs past its capacity.
TEST(GpuBiomeArena, TheArenaBudgetDropsJobs) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 12);
    ASSERT_OK(rig);
    ASSERT_TRUE(settle(*g, *rig, b, glm::vec3(10.0F, 0.0F, -20.0F), tiles, rs));
    EXPECT_GT(rig->pass.stats().dropped, 0U);
    EXPECT_LE(rig->pass.planner().admitted_arena_chunks(), 12U);
    EXPECT_LE(rig->arena.stats().chunks, 12U);
    EXPECT_EQ(rig->arena.stats().capacity, 12U * s::k_biome_chunk_instances);
    // Growing it admits them again (a new buffer, every job expanded anew).
    ASSERT_OK(rig->arena.set_capacity(4096));
    rig->pass.set_arena_budget(4096);
    ASSERT_TRUE(settle(*g, *rig, b, glm::vec3(10.0F, 0.0F, -20.0F), tiles, rs));
    EXPECT_EQ(rig->pass.stats().dropped, 0U);
}

std::uint32_t chunks_in_entries(const r::BiomeArena& arena, std::uint32_t recipe = UINT32_MAX) {
    std::uint32_t n = 0;
    for (const auto& [key, e] : arena.entries()) {
        if (recipe == UINT32_MAX || key.job.recipe == recipe) n += static_cast<std::uint32_t>(e.chunks.size());
    }
    return n;
}

std::multiset<std::uint32_t> chunks_of(const r::BiomeArena& arena, std::uint32_t recipe) {
    std::multiset<std::uint32_t> out;
    for (const auto& [key, e] : arena.entries()) {
        if (key.job.recipe == recipe) out.insert(e.chunks.begin(), e.chunks.end());
    }
    return out;
}

// A frame prepared but never recorded (its graph not executed): the next
// prepare frees what it staged at once (never written), keeps what earlier
// frames committed, and the chunk accounting stays whole.
TEST(GpuBiomeArena, AnUnrecordedFrameIsRolledBack) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 eye(10.0F, 0.0F, -20.0F);
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    // Settling re-expands now and then (recounted jobs): let that drain.
    for (std::uint32_t i = 0; i < r::biome_place_ring; ++i) ASSERT_TRUE(frame(*g, *rig, &b, eye, tiles, rs));
    ASSERT_EQ(rig->arena.stats().quarantined, 0U);
    const std::size_t entries = rig->arena.entries().size();
    const std::multiset<std::uint32_t> trees = chunks_of(rig->arena, 0);
    const std::uint32_t shrubs = chunks_in_entries(rig->arena, 1);
    ASSERT_GT(shrubs, 0U);

    // The shrubs' model changes: the next prepare quarantines their chunks
    // and stages them anew, but the frame is never recorded.
    std::vector<r::BiomeArenaRecipe> changed = rs;
    changed[1].revision = 42;
    rig->lod.begin_frame();
    ASSERT_OK(rig->pass.prepare(&b, 1, eye, tiles.gpu, part_counts(changed)));
    ASSERT_OK(rig->arena.prepare(rig->pass, changed, k_salt, rig->lod));
    EXPECT_GT(rig->arena.stats().expanding, 0U);
    // The next (recorded) frame: the staged chunks came back at once, the
    // old ones are still in quarantine, the trees never moved.
    ASSERT_TRUE(frame(*g, *rig, &b, eye, tiles, changed));
    EXPECT_EQ(rig->arena.entries().size(), entries);
    EXPECT_EQ(chunks_of(rig->arena, 0), trees);
    EXPECT_EQ(rig->arena.stats().quarantined, shrubs);
    EXPECT_EQ(chunks_in_entries(rig->arena), rig->arena.stats().chunks);
    // Nothing leaked: entries, quarantine and the free list add up.
    EXPECT_LE(rig->arena.stats().chunks + rig->arena.stats().quarantined, rig->arena.capacity_chunks());
    // And once the quarantine is over, only the entries hold chunks.
    for (std::uint32_t i = 0; i < r::biome_place_ring; ++i) ASSERT_TRUE(frame(*g, *rig, &b, eye, tiles, changed));
    EXPECT_EQ(rig->arena.stats().quarantined, 0U);
    EXPECT_EQ(chunks_in_entries(rig->arena), rig->arena.stats().chunks);
}

// A freed chunk is not handed out again for biome_place_ring prepares (the
// frames in flight may still draw it), then is. With an arena that fits the
// placements exactly, a re-expanded recipe waits out the quarantine and
// comes back in the same chunks.
TEST(GpuBiomeArena, FreedChunksWaitOutTheQuarantine) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    const glm::vec3 eye(10.0F, 0.0F, -20.0F);
    std::uint32_t exact = 0;
    {
        auto roomy = make_rig(*g, 4096);
        ASSERT_OK(roomy);
        ASSERT_TRUE(settle(*g, *roomy, b, eye, tiles, rs));
        exact = roomy->arena.stats().chunks;
    }
    auto rig = make_rig(*g, exact);
    ASSERT_OK(rig);
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    ASSERT_EQ(rig->pass.stats().dropped, 0U);
    ASSERT_EQ(rig->arena.stats().chunks, exact);
    const std::multiset<std::uint32_t> shrubs = chunks_of(rig->arena, 1);
    ASSERT_FALSE(shrubs.empty());

    std::vector<r::BiomeArenaRecipe> changed = rs;
    changed[1].revision = 7;
    for (std::uint32_t i = 0; i < r::biome_place_ring; ++i) {
        ASSERT_TRUE(frame(*g, *rig, &b, eye, tiles, changed));
        EXPECT_TRUE(chunks_of(rig->arena, 1).empty()) << "prepare " << i << ": reused a quarantined chunk";
        EXPECT_GT(rig->arena.stats().waiting, 0U);
    }
    ASSERT_TRUE(frame(*g, *rig, &b, eye, tiles, changed));
    EXPECT_EQ(chunks_of(rig->arena, 1), shrubs);
    EXPECT_EQ(rig->arena.stats().waiting, 0U);
}

// The arena shrinking while entries are in use: every job is expanded anew
// into the smaller buffer, within it.
TEST(GpuBiomeArena, ShrinkingReexpandsWithinTheNewCapacity) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 eye(10.0F, 0.0F, -20.0F);
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    ASSERT_GT(rig->arena.stats().chunks, 12U);
    ASSERT_OK(rig->arena.set_capacity(12));
    EXPECT_TRUE(rig->arena.entries().empty()); // dropped with the old buffer
    rig->pass.set_arena_budget(rig->arena.capacity_chunks());
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    EXPECT_FALSE(rig->arena.entries().empty());
    EXPECT_GT(rig->pass.stats().dropped, 0U);
    for (const auto& [key, e] : rig->arena.entries()) {
        for (const std::uint32_t c : e.chunks) EXPECT_LT(c, 12U);
    }
    EXPECT_LE(rig->arena.stats().chunks, 12U);
}

// A failed allocation leaves no arena and a capacity of 0, so the planner
// admits nothing to draw (nothing waits forever); the same size is retried
// on later calls and the biome comes back once it succeeds.
TEST(GpuBiomeArena, AFailedAllocationIsRetried) {
    QUAT_REQUIRE_GPU(g);
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 eye(10.0F, 0.0F, -20.0F);
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    // Clamped to what one storage-buffer range can hold (lavapipe: 128 MiB).
    EXPECT_LE(rig->arena.capacity_chunks(), rig->arena.max_chunks());
    const std::uint32_t size = std::min(600U, rig->arena.max_chunks() - 1);
    ASSERT_NE(size, rig->arena.capacity_chunks());

    rig->arena.simulate_allocation_failure(true);
    EXPECT_FALSE(rig->arena.set_capacity(size).has_value());
    EXPECT_EQ(rig->arena.capacity_chunks(), 0U);
    EXPECT_EQ(rig->arena.stats().capacity, 0U);
    EXPECT_NE(rig->arena.error().find("simulated failure"), std::string::npos) << rig->arena.error();
    // As the runtime does each frame: the budget follows the capacity.
    const auto runtime_frame = [&] {
        (void)rig->arena.set_capacity(size);
        rig->pass.set_arena_budget(rig->arena.capacity_chunks());
        return frame(*g, *rig, &b, eye, tiles, rs);
    };
    for (int i = 0; i < 8; ++i) ASSERT_TRUE(runtime_frame());
    EXPECT_TRUE(rig->arena.entries().empty());
    EXPECT_EQ(rig->arena.stats().waiting, 0U); // not admitted, so not waiting
    EXPECT_GT(rig->pass.stats().dropped, 0U);

    rig->arena.simulate_allocation_failure(false);
    bool back = false;
    for (std::uint32_t i = 0; i <= r::BiomeArena::k_retry_frames + 1 && !back; ++i) {
        ASSERT_TRUE(runtime_frame());
        back = rig->arena.capacity_chunks() == size;
    }
    ASSERT_TRUE(back);
    EXPECT_TRUE(rig->arena.error().empty());
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    EXPECT_FALSE(rig->arena.entries().empty());
    EXPECT_EQ(rig->pass.stats().dropped, 0U);
}

// The draws the arena appends cull like the CPU reference culls the same
// records: every record of the keep-all view, and in the camera's view the
// same set (up to records within a hair of a plane).
TEST(GpuBiomeArena, ItsDrawsCullAsTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    const Tiles tiles = make_tiles(*g);
    const s::Biome b = quat::test::biome::biome();
    auto box = quat::test::cull::unit_box(*g, false);
    ASSERT_OK(box);
    const std::vector<r::BiomeArenaRecipe> rs = recipes(&*box);
    auto rig = make_rig(*g, 4096);
    ASSERT_OK(rig);
    const glm::vec3 eye(10.0F, 40.0F, -20.0F);
    ASSERT_TRUE(settle(*g, *rig, b, eye, tiles, rs));
    const std::vector<r::InstanceData> records = read_buffer<r::InstanceData>(*g, rig->arena.buffer());

    // One more frame, with the cull: the arena's draws in a list with one
    // CPU instance ahead of them.
    rig->lod.begin_frame();
    ASSERT_OK(rig->pass.prepare(&b, 1, eye, tiles.gpu, part_counts(rs)));
    ASSERT_OK(rig->arena.prepare(rig->pass, rs, k_salt, rig->lod));
    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle h = rig->pass.add_to_graph(graph);
    const rhi::ResourceHandle arena = rig->arena.add_to_graph(
        graph, h, rhi::buffer_device_address(g->device.handle(), rig->pass.instances()), rig->pass.instances().size());
    ASSERT_TRUE(arena.valid());
    r::InstancedDrawList list;
    list.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    list.draws.push_back({.mesh = &*box, .first_instance = 0, .instance_count = 1});
    rig->arena.append_draws(arena, rs, list, nullptr);
    ASSERT_EQ(list.draws.size(), 4U); // the CPU draw, two tree parts, one shrub part
    r::InstanceBuffer instances;
    auto address = instances.upload(g->device, g->allocator, list.instances);
    ASSERT_OK(address);
    auto culler = r::InstanceCuller::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(culler);
    const occ::Camera cam = occ::look_at(eye, glm::vec3(60.0F, 0.0F, -120.0F), 60.0F, 1.0F, 0.1F, 400.0F);
    const std::array<r::CullViewGpu, 2> views{r::camera_cull_view(cam.view_proj), r::keep_all_cull_view()};
    r::InstanceCullInput in;
    in.instances = *address;
    in.views = views;
    in.camera = cam.position;
    ASSERT_OK(culler->add_to_graph(graph, list, in));
    const std::size_t draws = list.draws.size();
    const std::size_t commands = culler->command_count();
    auto cmds = quat::test::cull::read_back(*g, graph, culler->outputs().commands, views.size() * commands * 20,
                                            "test_commands");
    ASSERT_OK(cmds);
    auto counts = quat::test::cull::read_back(*g, graph, culler->outputs().draw_counts, views.size() * draws * 2 * 4,
                                              "test_counts");
    ASSERT_OK(counts);
    ASSERT_OK(quat::test::cull::run(*g, graph));
    const std::vector<std::uint32_t> cmd = quat::test::cull::host_u32(*cmds, views.size() * commands * 5);
    const std::vector<std::uint32_t> cnt = quat::test::cull::host_u32(*counts, views.size() * draws * 2);

    // The reference over the same draws, chunks and records.
    std::vector<r::CullDrawGpu> ref_draws;
    std::vector<r::CullChunkGpu> chunks;
    for (std::uint32_t d = 1; d < draws; ++d) {
        const r::InstancedDraw& src = list.draws[d];
        r::CullDrawGpu cd;
        cd.local_sphere = {0.0F, 0.0F, 0.0F, std::sqrt(3.0F) * 0.5F};
        cd.first_instance = src.first_instance;
        cd.instance_count = src.instance_count;
        cd.command_count = 2;
        cd.source = r::cull_source_gpu;
        r::append_cull_chunks(d - 1, src.first_instance, src.instance_count,
                              std::span<const r::InstanceRun>(list.runs).subspan(src.first_run, src.run_count), chunks);
        ref_draws.push_back(cd);
    }
    std::uint64_t compared = 0;
    for (std::size_t v = 0; v < views.size(); ++v) {
        const r::ResolvedCullView rv = r::resolve_cull_view(views[v], r::GpuCascades{});
        for (std::uint32_t d = 1; d < draws; ++d) {
            const r::CullDrawGpu& cd = ref_draws[d - 1];
            // The GPU's solid survivors (one level, one submesh: draw d's
            // first command).
            const std::uint32_t first_command = 2 * d;
            const std::uint32_t gpu = cnt[(v * draws + d) * 2] > 0 ? cmd[(v * commands + first_command) * 5 + 1] : 0U;
            // The reference's, with records on a plane (radius +-0.1 %)
            // counted as either.
            std::uint32_t sure = 0;
            std::uint32_t maybe = 0;
            for (const r::CullChunkGpu& c : chunks) {
                if (c.draw != d - 1) continue;
                for (std::uint32_t t = 0; t < c.live; ++t) {
                    const glm::vec4 sp = r::world_sphere(records[c.source_first + t].model, cd.local_sphere);
                    const bool lo = r::cull_accepts(rv, cd, {glm::vec3(sp), sp.w * 0.999F}, cam.position);
                    const bool hi = r::cull_accepts(rv, cd, {glm::vec3(sp), sp.w * 1.001F}, cam.position);
                    sure += lo && hi ? 1U : 0U;
                    maybe += lo != hi ? 1U : 0U;
                }
            }
            EXPECT_GE(gpu, sure) << "view " << v << " draw " << d;
            EXPECT_LE(gpu, sure + maybe) << "view " << v << " draw " << d;
            if (v == 1) EXPECT_EQ(gpu, cd.instance_count); // keep-all
            compared += cd.instance_count;
        }
    }
    EXPECT_GT(compared, 1000U);
    // The camera really culls.
    const std::uint32_t camera_trees = cnt[(0 * draws + 1) * 2] > 0 ? cmd[(0 * commands + 2) * 5 + 1] : 0U;
    EXPECT_LT(camera_trees, list.draws[1].instance_count);
}

} // namespace
