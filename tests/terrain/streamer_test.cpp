// Terrain streaming: the window fills, follows the camera, and adjacent tiles
// share bit-identical edges (the seam guarantee).

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "engine/terrain/streamer.hpp"
#include "engine/core/async_lockstep.hpp"
#include "support/async_lockstep_scope.hpp"

namespace {

using engine::terrain::Heightmap;
using engine::terrain::TerrainParams;
using engine::terrain::TerrainStreamer;

[[nodiscard]] TerrainParams small_tiles() {
    TerrainParams base;
    base.resolution = 65;
    base.tile_size_m = 64.0F;
    base.height_m = 10.0F;
    base.octaves = 4;
    base.erosion_droplets = 2'000; // exercises the edge fade
    return base;
}

[[nodiscard]] bool has_tile(const std::vector<glm::ivec2>& tiles, glm::ivec2 c) {
    return std::find(tiles.begin(), tiles.end(), c) != tiles.end();
}

TEST(TerrainStreaming, BlockingUpdateFillsTheWindow) {
    TerrainStreamer streamer(small_tiles(), 1);
    const TerrainStreamer::Events events = streamer.update(glm::vec2(0.0F), /*block=*/true);
    EXPECT_EQ(streamer.maps().size(), 9U) << "expected a 3x3 window";
    EXPECT_EQ(events.ready.size(), 9U);
    EXPECT_TRUE(events.removed.empty());
}

// busy() is what a capture settles on (capture_settle.hpp, #419): it stays
// true from the moment a tile is wanted until update() has put it into
// maps(), not only while the worker runs, so a capture never lands between
// a finished tile and its arrival in the window.
TEST(TerrainStreaming, BusyUntilTheMainThreadHasCollectedEveryTile) {
    TerrainStreamer streamer(small_tiles(), 1);
    EXPECT_FALSE(streamer.busy());
    (void)streamer.update(glm::vec2(0.0F)); // starts the first tile
    EXPECT_TRUE(streamer.busy());
    EXPECT_TRUE(streamer.maps().empty());
    // However long the worker has had, nothing is collected without update().
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_TRUE(streamer.busy());
    EXPECT_TRUE(streamer.maps().empty());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (streamer.busy() && std::chrono::steady_clock::now() < deadline) {
        (void)streamer.update(glm::vec2(0.0F));
        // Never idle with the window incomplete.
        if (!streamer.busy()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(streamer.busy());
    EXPECT_EQ(streamer.maps().size(), 9U) << "idle before the window was complete";
}

TEST(TerrainStreaming, AdjacentTilesShareBitIdenticalEdges) {
    TerrainStreamer streamer(small_tiles(), 1);
    (void)streamer.update(glm::vec2(0.0F), /*block=*/true);
    ASSERT_TRUE(streamer.maps().contains(glm::ivec2(0, 0)));
    ASSERT_TRUE(streamer.maps().contains(glm::ivec2(1, 0)));

    // Tile (0,0)'s +x edge must equal tile (1,0)'s -x edge bit-exactly.
    const Heightmap& a = streamer.maps().at(glm::ivec2(0, 0));
    const Heightmap& b = streamer.maps().at(glm::ivec2(1, 0));
    ASSERT_TRUE(a.valid());
    ASSERT_TRUE(b.valid());
    ASSERT_EQ(a.resolution, b.resolution);
    const std::uint32_t res = a.resolution;
    for (std::uint32_t z = 0; z < res; ++z) {
        const float ha = a.heights[static_cast<std::size_t>(z) * res + (res - 1)];
        const float hb = b.heights[static_cast<std::size_t>(z) * res + 0];
        ASSERT_EQ(std::memcmp(&ha, &hb, sizeof(float)), 0)
            << "tiles diverge at the seam, row " << z << ": " << ha << " vs " << hb;
    }
}

TEST(TerrainStreaming, MovingOneTileEastSwapsOneColumn) {
    const TerrainParams base = small_tiles();
    TerrainStreamer streamer(base, 1);
    (void)streamer.update(glm::vec2(0.0F), /*block=*/true);

    const TerrainStreamer::Events events =
        streamer.update(glm::vec2(base.tile_size_m, 0.0F), /*block=*/true);
    EXPECT_EQ(streamer.maps().size(), 9U) << "window size changed after a move";
    EXPECT_EQ(events.removed.size(), 3U);
    EXPECT_EQ(events.ready.size(), 3U);
    for (int z = -1; z <= 1; ++z) {
        EXPECT_TRUE(has_tile(events.ready, {2, z})) << "column x=2 not loaded, z=" << z;
        EXPECT_TRUE(has_tile(events.removed, {-1, z})) << "column x=-1 not dropped, z=" << z;
    }
    EXPECT_TRUE(streamer.maps().contains(glm::ivec2(2, 0)));
    EXPECT_FALSE(streamer.maps().contains(glm::ivec2(-1, 0)));
}

// Issue #38: changing the stream radius resizes the window around the tiles
// already loaded instead of regenerating the world.
TEST(TerrainStreaming, RadiusChangeKeepsLoadedTiles) {
    TerrainStreamer streamer(small_tiles(), 1);
    (void)streamer.update(glm::vec2(0.0F), /*block=*/true);
    const float* centre = streamer.maps().at(glm::ivec2(0, 0)).heights.data();

    streamer.set_radius(2);
    TerrainStreamer::Events events = streamer.update(glm::vec2(0.0F), /*block=*/true);
    EXPECT_EQ(streamer.maps().size(), 25U);
    EXPECT_EQ(events.ready.size(), 16U) << "only the new ring is generated";
    EXPECT_TRUE(events.removed.empty());
    EXPECT_EQ(streamer.maps().at(glm::ivec2(0, 0)).heights.data(), centre)
        << "the loaded tile was kept, not regenerated";

    streamer.set_radius(0);
    events = streamer.update(glm::vec2(0.0F), /*block=*/true);
    EXPECT_EQ(streamer.maps().size(), 1U);
    EXPECT_EQ(events.removed.size(), 24U);
    EXPECT_TRUE(events.ready.empty());
}

TEST(TerrainParamsShape, OnlyGenerationFieldsChangeTheShape) {
    const TerrainParams a = small_tiles();
    TerrainParams b = a;
    b.world_tile = glm::ivec2(3, -2); // set per streamed tile
    EXPECT_TRUE(engine::terrain::same_shape(a, b));
    b.seed += 1;
    EXPECT_FALSE(engine::terrain::same_shape(a, b));
    b = a;
    b.grid.talus = 0.7F;
    EXPECT_FALSE(engine::terrain::same_shape(a, b));
    b = a;
    b.grid.relax_cycles += 1; // talus relaxation (#90) changes the heights
    EXPECT_FALSE(engine::terrain::same_shape(a, b));
}

// #604: a CPU worker's tile lands on the same update call in a reproducible
// run, whatever the tile costs and however long the worker has had. The
// worker is long finished at the second call here (the test sleeps), so
// free-running would take the tile on the second call; lockstep takes it on
// the poll async_lockstep_polls after the one that started it.
TEST(TerrainStreaming, LockstepLandsACpuTileOnTheSameUpdateWhateverItCosts) {
    const quat::test::AsyncLockstepScope lockstep(true);
    std::vector<int> landed_on;
    for (const std::uint32_t resolution : {17U, 33U, 65U}) {
        TerrainParams base = small_tiles();
        base.resolution = resolution;
        base.erosion_droplets = 0;
        TerrainStreamer streamer(base, 1);
        int landed = 0;
        for (int call = 1; call <= 8 && landed == 0; ++call) {
            if (!streamer.update(glm::vec2(0.0F)).ready.empty()) landed = call;
            std::this_thread::sleep_for(std::chrono::milliseconds(150)); // the worker is done
        }
        landed_on.push_back(landed);
    }
    ASSERT_EQ(landed_on.size(), 3U);
    EXPECT_EQ(landed_on[0], static_cast<int>(engine::core::async_lockstep_polls) + 1)
        << "the update that starts the job, then the polls up to the lockstep one";
    EXPECT_EQ(landed_on[1], landed_on[0]);
    EXPECT_EQ(landed_on[2], landed_on[0]);
}

TEST(TerrainStreaming, FreeRunningTakesAFinishedCpuTileOnTheNextUpdate) {
    const quat::test::AsyncLockstepScope free_running(false);
    TerrainParams base = small_tiles();
    base.resolution = 17;
    base.erosion_droplets = 0;
    TerrainStreamer streamer(base, 1);
    EXPECT_TRUE(streamer.update(glm::vec2(0.0F)).ready.empty()) << "the first call starts the job";
    std::this_thread::sleep_for(std::chrono::milliseconds(300)); // the worker is done
    EXPECT_FALSE(streamer.update(glm::vec2(0.0F)).ready.empty());
}

} // namespace
