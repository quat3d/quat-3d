// Biome placement blocks (ROADMAP R14.4; engine/scene/biome_blocks.hpp):
// residency with hysteresis, the admission order and budget, tile
// signatures, and that the in-range admitted set depends on the camera
// position only, not on the path that brought it there.

#include <algorithm>
#include <cstdint>
#include <set>
#include <vector>

#include <gtest/gtest.h>

#include "engine/scene/biome.hpp"
#include "engine/scene/biome_blocks.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;

s::Biome two_recipes() {
    s::Biome b;
    s::BiomeRecipe trees;
    trees.name = "trees";
    trees.density = 0.02F;
    trees.priority = 1;
    trees.range_m = 600.0F;
    s::BiomeRecipe grass;
    grass.name = "grass";
    grass.density = 2.0F;
    grass.range_m = 150.0F;
    b.recipes = {trees, grass};
    return b;
}

// A 4 km square of 1 km tiles.
std::vector<s::BiomeTileRef> tiles() {
    std::vector<s::BiomeTileRef> out;
    for (int z = -2; z < 2; ++z) {
        for (int x = -2; x < 2; ++x) out.push_back({glm::vec2(x, z) * 1000.0F, 1000.0F, 7});
    }
    return out;
}

// A deterministic count per job, as the GPU would report.
std::uint32_t fake_count(const s::BiomeJobKey& k) {
    const auto h = static_cast<std::uint32_t>(k.block.x * 73856093 ^ k.block.y * 19349663) ^ (k.recipe * 83492791U);
    return k.recipe == 0 ? 50 + h % 200 : 2000 + h % 3000;
}

// Counts every job the planner lists, as the pass does over frames.
void settle(s::BiomeBlockPlanner& p, const s::Biome& b, glm::vec2 camera, const std::vector<s::BiomeTileRef>& t) {
    for (int frame = 0; frame < 4; ++frame) {
        (void)p.update(b, 1, camera, t);
        for (const s::BiomeJob& j : p.jobs()) p.set_count(j.key, j.signature, fake_count(j.key));
    }
}

std::set<std::pair<std::uint32_t, std::pair<int, int>>> admitted_in_range(const s::BiomeBlockPlanner& p) {
    std::set<std::pair<std::uint32_t, std::pair<int, int>>> out;
    for (const s::BiomeJob& j : p.jobs()) {
        if (j.admitted && j.in_range) out.insert({j.key.recipe, {j.key.block.x, j.key.block.y}});
    }
    return out;
}

TEST(BiomeBlocks, ResidencyFollowsRangeWithHysteresis) {
    const s::Biome b = two_recipes();
    s::BiomeBlockPlanner p;
    const auto t = tiles();
    settle(p, b, glm::vec2(10.0F, 10.0F), t);
    for (const s::BiomeJob& j : p.jobs()) {
        EXPECT_TRUE(j.in_range);
        EXPECT_LT(j.distance, b.recipes[j.key.recipe].range_m);
        EXPECT_TRUE(j.admitted);
    }
    const auto count_grass = [&] {
        return std::ranges::count_if(p.jobs(), [](const s::BiomeJob& j) { return j.key.recipe == 1; });
    };
    const auto before = count_grass();
    EXPECT_GT(before, 4);
    // 40 m east: blocks fall out of range but stay within the 64 m band.
    settle(p, b, glm::vec2(50.0F, 10.0F), t);
    const bool band = std::ranges::any_of(p.jobs(), [](const s::BiomeJob& j) { return !j.in_range; });
    EXPECT_TRUE(band);
    for (const s::BiomeJob& j : p.jobs()) {
        EXPECT_LT(j.distance, b.recipes[j.key.recipe].range_m + s::k_biome_block_hysteresis_m);
    }
    // Far away: everything from the first spot is gone.
    settle(p, b, glm::vec2(1500.0F, 1500.0F), t);
    for (const s::BiomeJob& j : p.jobs()) EXPECT_LT(j.distance, 700.0F);
}

TEST(BiomeBlocks, OrderAndBudgetDropTheFarthestAndLowestPriorityFirst) {
    const s::Biome b = two_recipes();
    s::BiomeBlockPlanner roomy;
    const auto t = tiles();
    settle(roomy, b, glm::vec2(0.0F), t);
    EXPECT_EQ(roomy.dropped(), 0U);
    // Ordered: in range first, then by distance, then priority.
    const auto jobs = roomy.jobs();
    for (std::size_t i = 1; i < jobs.size(); ++i) {
        const s::BiomeJob& a = jobs[i - 1];
        const s::BiomeJob& c = jobs[i];
        EXPECT_TRUE(a.in_range >= c.in_range);
        if (a.in_range == c.in_range) EXPECT_LE(a.distance, c.distance);
        if (a.in_range == c.in_range && a.distance == c.distance) {
            EXPECT_GE(b.recipes[a.key.recipe].priority, b.recipes[c.key.recipe].priority);
        }
    }
    // Half the chunks: a prefix is admitted, the rest dropped, the nearest kept.
    s::BiomeBlockPlanner tight({.budget_chunks = roomy.admitted_chunks() / 2});
    settle(tight, b, glm::vec2(0.0F), t);
    EXPECT_GT(tight.dropped(), 0U);
    EXPECT_LE(tight.admitted_chunks(), roomy.admitted_chunks() / 2);
    bool seen_drop = false;
    float last_admitted = 0.0F;
    for (const s::BiomeJob& j : tight.jobs()) {
        if (j.admitted) {
            EXPECT_FALSE(seen_drop) << "admitted after a dropped job";
            last_admitted = j.distance;
        } else {
            seen_drop = true;
            EXPECT_GE(j.distance, last_admitted);
        }
    }
    // Deterministic: a second planner given the same inputs admits the same.
    s::BiomeBlockPlanner again({.budget_chunks = roomy.admitted_chunks() / 2});
    settle(again, b, glm::vec2(0.0F), t);
    EXPECT_EQ(admitted_in_range(again), admitted_in_range(tight));
}

// The draw arena's budget (R14.4 PR 3): a job charges its chunks times its
// recipe's part count, and admission stops at the first job that overruns
// either budget, the pool's or the arena's.
TEST(BiomeBlocks, AdmissionChargesTheArenaPerModelPart) {
    const s::Biome b = two_recipes();
    const auto t = tiles();
    const std::vector<std::uint32_t> parts{3, 1}; // a three-part tree, a one-part grass
    const auto settle_parts = [&](s::BiomeBlockPlanner& p) {
        for (int frame = 0; frame < 4; ++frame) {
            (void)p.update(b, 1, glm::vec2(0.0F), t, parts);
            for (const s::BiomeJob& j : p.jobs()) p.set_count(j.key, j.signature, fake_count(j.key));
        }
    };
    s::BiomeBlockPlanner roomy;
    settle_parts(roomy);
    EXPECT_EQ(roomy.dropped(), 0U);
    std::uint32_t want = 0;
    for (const s::BiomeJob& j : roomy.jobs()) want += j.chunks() * parts[j.key.recipe];
    EXPECT_EQ(roomy.admitted_arena_chunks(), want);
    EXPECT_GT(want, roomy.admitted_chunks()); // more parts than placements

    // Half the arena: a prefix fits, the pool budget is not what stops it.
    s::BiomeBlockPlanner tight({.arena_budget_chunks = want / 2});
    settle_parts(tight);
    EXPECT_GT(tight.dropped(), 0U);
    EXPECT_LE(tight.admitted_arena_chunks(), want / 2);
    EXPECT_LT(tight.admitted_chunks(), tight.config().budget_chunks);
    bool seen_drop = false;
    for (const s::BiomeJob& j : tight.jobs()) {
        if (j.admitted) EXPECT_FALSE(seen_drop) << "admitted after a dropped job";
        seen_drop = seen_drop || !j.admitted;
    }
    // A recipe with no drawn model (0 parts) charges the arena nothing.
    s::BiomeBlockPlanner no_trees({.arena_budget_chunks = want / 2});
    const std::vector<std::uint32_t> grass_only{0, 1};
    for (int frame = 0; frame < 4; ++frame) {
        (void)no_trees.update(b, 1, glm::vec2(0.0F), t, grass_only);
        for (const s::BiomeJob& j : no_trees.jobs()) no_trees.set_count(j.key, j.signature, fake_count(j.key));
    }
    std::uint32_t charged = 0;
    std::uint32_t trees_admitted = 0;
    for (const s::BiomeJob& j : no_trees.jobs()) {
        if (!j.admitted) continue;
        charged += j.key.recipe == 1 ? j.chunks() : 0U;
        trees_admitted += j.key.recipe == 0 ? 1U : 0U;
    }
    EXPECT_EQ(no_trees.admitted_arena_chunks(), charged);
    EXPECT_GT(trees_admitted, 0U);
}

// Hysteresis makes the resident set path-dependent, but not the in-range
// admitted set: two cameras reaching the same pose by different paths, under
// a budget that the band jobs would otherwise compete for, settle to it.
TEST(BiomeBlocks, TwoCameraPathsSettleToTheSameInRangeSet) {
    const s::Biome b = two_recipes();
    const auto t = tiles();
    s::BiomeBlockPlanner probe;
    settle(probe, b, glm::vec2(200.0F, -100.0F), t);
    const std::uint32_t budget = probe.admitted_chunks() * 3 / 4; // the band would not fit
    s::BiomeBlockPlanner a({.budget_chunks = budget});
    s::BiomeBlockPlanner c({.budget_chunks = budget});
    for (const glm::vec2 step : {glm::vec2(260.0F, -100.0F), glm::vec2(230.0F, -100.0F), glm::vec2(200.0F, -100.0F)}) {
        settle(a, b, step, t); // from the east, leaving a band behind
    }
    for (const glm::vec2 step : {glm::vec2(140.0F, -40.0F), glm::vec2(170.0F, -70.0F), glm::vec2(200.0F, -100.0F)}) {
        settle(c, b, step, t); // from the north-west
    }
    std::set<std::pair<std::uint32_t, std::pair<int, int>>> resident_a;
    std::set<std::pair<std::uint32_t, std::pair<int, int>>> resident_c;
    for (const s::BiomeJob& j : a.jobs()) resident_a.insert({j.key.recipe, {j.key.block.x, j.key.block.y}});
    for (const s::BiomeJob& j : c.jobs()) resident_c.insert({j.key.recipe, {j.key.block.x, j.key.block.y}});
    EXPECT_NE(resident_a, resident_c) << "the paths should leave different hysteresis bands";
    EXPECT_FALSE(admitted_in_range(a).empty());
    EXPECT_EQ(admitted_in_range(a), admitted_in_range(c));
    // And the budget did bind: some in-range job of the roomy probe is out.
    EXPECT_LT(admitted_in_range(a).size(), admitted_in_range(probe).size());
}

TEST(BiomeBlocks, TilesAndBiomeChangesForceARecount) {
    s::Biome b = two_recipes();
    auto t = tiles();
    s::BiomeBlockPlanner p;
    settle(p, b, glm::vec2(0.0F), t);
    ASSERT_TRUE(std::ranges::all_of(p.jobs(), [](const s::BiomeJob& j) { return j.count.has_value(); }));
    // A tile under the camera is re-baked: jobs over it lose their counts.
    for (auto& tile : t) {
        if (tile.origin_xz == glm::vec2(0.0F)) tile.revision = 8;
    }
    (void)p.update(b, 1, glm::vec2(0.0F), t);
    const auto stale = std::ranges::count_if(p.jobs(), [](const s::BiomeJob& j) { return !j.count; });
    EXPECT_GT(stale, 0);
    EXPECT_LT(stale, static_cast<long>(p.jobs().size()));
    // A count reported for the old signature is ignored.
    const s::BiomeJob* any_stale = nullptr;
    for (const s::BiomeJob& j : p.jobs()) {
        if (!j.count) any_stale = &j;
    }
    ASSERT_NE(any_stale, nullptr);
    const s::BiomeJobKey key = any_stale->key;
    p.set_count(key, any_stale->signature + 1, 5);
    for (const s::BiomeJob& j : p.jobs()) {
        if (j.key == key) EXPECT_FALSE(j.count.has_value());
    }
    // A new biome generation recounts everything; admission waits for counts.
    settle(p, b, glm::vec2(0.0F), t);
    b.recipes[1].density = 3.0F;
    (void)p.update(b, 2, glm::vec2(0.0F), t);
    EXPECT_TRUE(std::ranges::none_of(p.jobs(), [](const s::BiomeJob& j) { return j.count || j.admitted; }));
    // Signatures do not depend on tile order.
    auto shuffled = t;
    std::ranges::reverse(shuffled);
    EXPECT_EQ(s::biome_tiles_signature(t, glm::vec2(-50.0F), glm::vec2(50.0F)),
              s::biome_tiles_signature(shuffled, glm::vec2(-50.0F), glm::vec2(50.0F)));
}

} // namespace
} // namespace quat::test
