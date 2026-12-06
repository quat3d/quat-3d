// render.pick over GPU-sourced draws (R14.4 PR 3b): a pick id past the CPU
// instances resolves, through the snapshot of what each arena chunk held, to
// the biome placement drawn there.

#include <gtest/gtest.h>

#include "app/gpu_pick.hpp"
#include "engine/renderer/pick.hpp"

namespace {

using quat::app::GpuPickChunk;
using quat::app::GpuPickTable;
using quat::app::resolve_gpu_pick;

GpuPickTable table() {
    GpuPickTable t;
    t.object = 42;
    t.chunk_records = 1024;
    t.recipe_names = {"pines", "rocks"};
    t.chunks.resize(8);
    t.chunks[3] = {true, 1, {-2, 5}, 0, 2}; // the third chunk of a rocks job
    t.chunks[6] = {true, 0, {4, 4}, 1, 0};  // the first chunk of a pines job, its second part
    return t;
}

TEST(GpuPickTable, ResolvesRecordsPastTheOwnersToTheirPlacement) {
    const GpuPickTable t = table();
    constexpr std::size_t owners = 10;
    // Record 3 * 1024 + 7 of the arena: chunk 3, entry 7.
    auto hit = resolve_gpu_pick(static_cast<std::uint32_t>(owners + 3 * 1024 + 7 + 1), owners, t);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->recipe, 1U);
    EXPECT_EQ(hit->name, "rocks");
    EXPECT_EQ(hit->block, glm::ivec2(-2, 5));
    EXPECT_EQ(hit->placement, 2U * 1024U + 7U); // the job's third chunk
    EXPECT_EQ(hit->part, 0U);
    hit = resolve_gpu_pick(static_cast<std::uint32_t>(owners + 6 * 1024 + 1), owners, t);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->name, "pines");
    EXPECT_EQ(hit->placement, 0U);
    EXPECT_EQ(hit->part, 1U);
}

TEST(GpuPickTable, IdsOfNothingResolveToNothing) {
    const GpuPickTable t = table();
    constexpr std::size_t owners = 10;
    EXPECT_FALSE(resolve_gpu_pick(0, owners, t));                   // no geometry
    EXPECT_FALSE(resolve_gpu_pick(5, owners, t));                   // a CPU instance
    EXPECT_FALSE(resolve_gpu_pick(engine::renderer::pick_id_terrain, owners, t));
    EXPECT_FALSE(resolve_gpu_pick(static_cast<std::uint32_t>(owners + 1 + 1), owners, t)); // chunk 0: unused
    EXPECT_FALSE(resolve_gpu_pick(static_cast<std::uint32_t>(owners + 100 * 1024), owners, t)); // past the table
    EXPECT_FALSE(resolve_gpu_pick(static_cast<std::uint32_t>(owners + 3 * 1024 + 1), owners, GpuPickTable{}));
}

} // namespace
