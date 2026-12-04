// The composite terrain height (R27.2): page sampling and min/max bounds,
// the near window blending into the far field, and far-field streaming.

#include <chrono>
#include <cmath>
#include <cstdint>
#include <future>
#include <random>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "cdlod_world.hpp"
#include "engine/core/async_lockstep.hpp"
#include "engine/terrain/far_field.hpp"
#include "support/async_lockstep_scope.hpp"
#include "engine/terrain/generator.hpp"

namespace {

using namespace cdlod_test;
using engine::terrain::FarFieldPlacement;
using engine::terrain::FarFieldRequest;
using engine::terrain::FarFieldStreamer;
using engine::terrain::Heightmap;
using engine::terrain::TerrainParams;

TEST(TerrainHeightPages, SampleInterpolatesTexels) {
    const auto page = make_page(glm::ivec2(-64, 128), 4.0F, 17, false);
    EXPECT_FLOAT_EQ(page->page.sample(glm::vec2(-64.0F, 128.0F)), page->heights[0]);
    EXPECT_FLOAT_EQ(page->page.sample(glm::vec2(-60.0F, 128.0F)), page->heights[1]);
    const float mid = page->page.sample(glm::vec2(-62.0F, 128.0F));
    EXPECT_FLOAT_EQ(mid, 0.5F * (page->heights[0] + page->heights[1]));
    // Clamped outside.
    EXPECT_FLOAT_EQ(page->page.sample(glm::vec2(-1000.0F, 128.0F)), page->heights[0]);
}

TEST(TerrainHeightPages, BoundsContainEverySample) {
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 0.5F);
    std::mt19937 rng(3);
    std::uniform_real_distribution<float> pos(-1500.0F, 1500.0F);
    std::uniform_real_distribution<float> size(1.0F, 600.0F);
    std::uniform_real_distribution<float> t01(0.0F, 1.0F);
    for (int i = 0; i < 300; ++i) {
        const glm::vec2 lo(pos(rng), pos(rng));
        const glm::vec2 hi = lo + size(rng);
        const glm::vec2 mm = world.composite.bounds(lo, hi);
        ASSERT_LE(mm.x, mm.y);
        for (int k = 0; k < 40; ++k) {
            const glm::vec2 p = lo + (hi - lo) * glm::vec2(t01(rng), t01(rng));
            const float h = world.composite.height(p);
            ASSERT_GE(h, mm.x - 1e-3F);
            ASSERT_LE(h, mm.y + 1e-3F);
        }
    }
}

TEST(TerrainHeightPages, NearWindowBlendsIntoTheFarField) {
    const World world(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    const HeightComposite& h = world.composite;
    // Deep inside the window: the near tile exactly.
    const glm::vec2 inside(20.0F, 30.0F);
    EXPECT_FLOAT_EQ(h.near_weight(inside), 1.0F);
    EXPECT_NEAR(h.height(inside), base_height(inside) + detail_height(inside), 1e-3F);
    // Outside the window: the far field only.
    const glm::vec2 outside(400.0F, 30.0F);
    EXPECT_FLOAT_EQ(h.near_weight(outside), 0.0F);
    EXPECT_FLOAT_EQ(h.height(outside), h.far_height(outside));
    // The window's outer edge (x = 2 tiles) has weight 0 and the ramp is
    // continuous: no step anywhere along a line through it.
    EXPECT_FLOAT_EQ(h.near_weight(glm::vec2(2.0F * k_q, 30.0F)), 0.0F);
    float previous = h.height(glm::vec2(0.0F, 30.0F));
    for (float x = 0.25F; x < 3.0F * k_q; x += 0.25F) {
        const float now = h.height(glm::vec2(x, 30.0F));
        ASSERT_LT(std::abs(now - previous), 2.0F) << "step at x = " << x;
        previous = now;
    }
}

TEST(TerrainHeightPages, PresenceFadesATileIn) {
    World fading(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 0.0F);
    const glm::vec2 p(-40.0F, 10.0F); // inside an outer tile, (-1, 0)
    EXPECT_FLOAT_EQ(fading.composite.near_weight(p), 0.0F);
    const World half(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 0.5F);
    EXPECT_FLOAT_EQ(half.composite.near_weight(p), 0.5F);
    const World full(glm::ivec2(32, 32), glm::ivec2(0, 0), 1, 1.0F);
    EXPECT_GT(full.composite.near_weight(p), 0.5F);
}

TEST(TerrainHeightPages, GenerateRegionMatchesTileTexels) {
    TerrainParams p;
    p.resolution = 65;
    p.tile_size_m = 128.0F;
    p.height_m = 60.0F;
    p.octaves = 4;
    p.erosion_droplets = 0; // pure noise: the far field has no erosion
    p.world_tile = glm::ivec2(1, -1);
    const Heightmap tile = engine::terrain::generate(p);
    // The same lattice: tile (1,-1)'s minimum corner, anchor-relative.
    const glm::vec2 origin(0.5F * p.tile_size_m, -1.5F * p.tile_size_m);
    const Heightmap region = engine::terrain::generate_region(p, origin, p.tile_size_m, 65);
    ASSERT_TRUE(region.valid());
    float worst = 0.0F;
    for (std::size_t i = 0; i < tile.heights.size(); ++i) {
        worst = std::max(worst, std::abs(tile.heights[i] - region.heights[i]));
    }
    EXPECT_LT(worst, 0.01F) << "far field diverges from the tiles' noise field";
}

// Synchronous fake source recording its requests.
class FakeSource final : public engine::terrain::FarFieldSource {
public:
    std::vector<FarFieldRequest> requests;
    std::future<Heightmap> generate(const TerrainParams&, const FarFieldRequest& r,
                                    engine::terrain::CancelToken) override {
        requests.push_back(r);
        Heightmap m;
        m.resolution = r.resolution;
        m.tile_size_m = r.extent_m;
        m.heights.assign(static_cast<std::size_t>(r.resolution) * r.resolution, 1.0F);
        std::promise<Heightmap> done;
        done.set_value(std::move(m));
        return done.get_future();
    }
};

// A source whose worker takes `delay` to deliver (a real generator's solve).
class SlowSource final : public engine::terrain::FarFieldSource {
public:
    explicit SlowSource(std::chrono::milliseconds delay) : delay_(delay) {}
    std::future<Heightmap> generate(const TerrainParams&, const FarFieldRequest& r,
                                    engine::terrain::CancelToken) override {
        return std::async(std::launch::async, [r, d = delay_] {
            std::this_thread::sleep_for(d);
            Heightmap m;
            m.resolution = r.resolution;
            m.tile_size_m = r.extent_m;
            m.heights.assign(static_cast<std::size_t>(r.resolution) * r.resolution, 1.0F);
            return m;
        });
    }

private:
    std::chrono::milliseconds delay_;
};

[[nodiscard]] TerrainParams far_world() {
    TerrainParams p;
    p.resolution = 65;
    p.tile_size_m = 128.0F;
    return p;
}

TEST(TerrainFarField, BlockingUpdateFillsEveryLevelCoarsestFirst) {
    FakeSource source;
    engine::terrain::FarFieldConfig cfg;
    cfg.resolution = 65;
    FarFieldStreamer far(far_world(), cfg, &source);
    const auto changed = far.update(glm::vec2(10.0F, -20.0F), /*block=*/true);
    const std::uint32_t n = cfg.levels; // the default: four
    ASSERT_EQ(n, 4U);
    ASSERT_EQ(changed.size(), n);
    EXPECT_EQ(changed.front(), n - 1) << "the horizon level comes first";
    ASSERT_EQ(source.requests.size(), n);
    // Extents of 4, 16, 64 and 256 tiles, each covering the eye.
    for (std::uint32_t i = 0; i < n; ++i) {
        const FarFieldPlacement& p = far.levels()[i].placement;
        EXPECT_EQ(p.extent(), (4 << (2 * i)) * k_q);
        const glm::vec2 d = glm::abs(glm::vec2(10.0F, -20.0F) - glm::vec2(p.centre()));
        EXPECT_LE(std::max(d.x, d.y), static_cast<float>(p.extent()) / 16.0F + 1.0F);
        EXPECT_FLOAT_EQ(source.requests[n - 1 - i].extent_m,
                        static_cast<float>(p.extent()) * k_quad_m);
    }
    // Lattice 0 is tile (0,0)'s minimum corner: half a tile off the anchor.
    const FarFieldPlacement& p0 = far.levels()[0].placement;
    EXPECT_FLOAT_EQ(source.requests[n - 1].origin_m.x,
                    static_cast<float>(p0.origin.x) * k_quad_m - 64.0F);
}

TEST(TerrainFarField, LevelsRecentreOnlyPastTheirSnapStep) {
    FakeSource source;
    engine::terrain::FarFieldConfig cfg;
    cfg.resolution = 65;
    FarFieldStreamer far(far_world(), cfg, &source);
    (void)far.update(glm::vec2(0.0F), true);
    source.requests.clear();
    // Level 0 spans 256 lattice units: its snap step is 32.
    EXPECT_TRUE(far.update(glm::vec2(20.0F, 0.0F), true).empty());
    EXPECT_TRUE(source.requests.empty());
    const auto changed = far.update(glm::vec2(40.0F, 0.0F), true);
    ASSERT_EQ(changed, std::vector<std::uint32_t>{0U}) << "only the finest level moves";
    EXPECT_EQ(far.levels()[0].placement.centre().x, 32);
    // A long move recentres every level.
    source.requests.clear();
    (void)far.update(glm::vec2(5000.0F, -3000.0F), true);
    EXPECT_EQ(source.requests.size(), cfg.levels);
}

TEST(TerrainFarField, KeepsOldHeightsUntilTheNewOnesArrive) {
    FakeSource source;
    engine::terrain::FarFieldConfig cfg;
    cfg.resolution = 65;
    FarFieldStreamer far(far_world(), cfg, &source);
    (void)far.update(glm::vec2(0.0F), true);
    const FarFieldPlacement before = far.levels()[0].placement;
    // Non-blocking: the request starts, the old level stays valid meanwhile.
    (void)far.update(glm::vec2(100.0F, 0.0F), false);
    EXPECT_TRUE(far.levels()[0].map.valid());
    const auto changed = far.update(glm::vec2(100.0F, 0.0F), false);
    EXPECT_FALSE(changed.empty());
    EXPECT_NE(far.levels()[0].placement, before);
}

} // namespace

// #529: in a reproducible run the first level lands on the same update call
// whatever the worker's speed (free-running, a 150 ms job lands a call or two
// later than a 1 ms one, depending on the frame period).
TEST(TerrainFarField, LockstepLandsALevelOnTheSameUpdateWhateverTheSourceSpeed) {
    const quat::test::AsyncLockstepScope lockstep(true);
    engine::terrain::FarFieldConfig cfg;
    cfg.resolution = 65;
    std::vector<int> landed_on;
    for (const auto delay : {std::chrono::milliseconds(0), std::chrono::milliseconds(2),
                             std::chrono::milliseconds(150)}) {
        SlowSource source(delay);
        FarFieldStreamer far(far_world(), cfg, &source);
        int call = 0;
        int landed = 0;
        while (landed == 0 && call < 10) {
            ++call;
            if (!far.update(glm::vec2(0.0F), false).empty()) landed = call;
        }
        landed_on.push_back(landed);
    }
    ASSERT_EQ(landed_on.size(), 3U);
    EXPECT_GT(landed_on[0], 0);
    EXPECT_EQ(landed_on[1], landed_on[0]);
    EXPECT_EQ(landed_on[2], landed_on[0]);
}
