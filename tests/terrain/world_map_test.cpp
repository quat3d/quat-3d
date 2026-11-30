// Vista world pass (R27.1): stream-power erosion determinism, thread-count
// independence, the base level, drainage and the cache.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <future>
#include <memory>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "engine/terrain/threads.hpp"
#include "engine/terrain/world_map.hpp"

namespace {

using namespace engine::terrain;

[[nodiscard]] VistaParams small_world() {
    VistaParams p;
    p.world_resolution = 129;
    p.world_size_m = 32768.0F;
    p.stream_power_steps = 300;
    return p;
}

[[nodiscard]] bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

// Restores the generator's thread count when a test ends.
struct ThreadsGuard {
    ~ThreadsGuard() { set_generator_threads(0); }
};

class WorldMapTest : public ::testing::Test {
protected:
    static const WorldMap& reference() {
        static const WorldMap map = build_world_map(small_world());
        return map;
    }
};

TEST_F(WorldMapTest, IsValidAndSpansTheRelief) {
    const WorldMap& m = reference();
    ASSERT_TRUE(m.valid());
    const VistaParams p = small_world();
    EXPECT_FLOAT_EQ(m.max_height, p.relief_m);
    for (std::size_t i = 0; i < m.height.size(); ++i) {
        ASSERT_GE(m.height[i], 0.0F);
        ASSERT_LE(m.height[i], p.relief_m * 1.0001F);
        ASSERT_GE(m.uplift[i], 0.0F);
        ASSERT_LE(m.uplift[i], 1.0F);
        ASSERT_GE(m.drainage[i], 0.0F);
        ASSERT_LE(m.drainage[i], 1.0F);
        ASSERT_GE(m.ridge[i], 0.0F);
        ASSERT_LE(m.ridge[i], 1.0F);
    }
}

TEST_F(WorldMapTest, SameParamsGiveTheSameBits) {
    const WorldMap again = build_world_map(small_world());
    EXPECT_TRUE(same_bits(again.height, reference().height));
    EXPECT_TRUE(same_bits(again.drainage, reference().drainage));
}

TEST_F(WorldMapTest, OneThreadAndManyThreadsAgreeBitForBit) {
    const ThreadsGuard guard;
    set_generator_threads(1);
    const WorldMap one = build_world_map(small_world());
    set_generator_threads(7);
    const WorldMap seven = build_world_map(small_world());
    EXPECT_TRUE(same_bits(one.height, seven.height));
    EXPECT_TRUE(same_bits(one.drainage, seven.drainage));
    EXPECT_TRUE(same_bits(one.ridge, seven.ridge));
}

// The world is the same bits on every platform and compiler (Linux, macOS,
// Windows CI): only correctly rounded IEEE operations, no FMA contraction
// (world_map.hpp, "Determinism"). A change to the world pass changes these
// on purpose; update them then.
TEST_F(WorldMapTest, GoldenBitsMatchOnEveryPlatform) {
    const auto fnv = [](const std::vector<float>& v) {
        std::uint64_t h = 1469598103934665603ULL;
        for (const float f : v) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &f, sizeof bits);
            for (int b = 0; b < 4; ++b) {
                h ^= (bits >> (8 * b)) & 0xFFU;
                h *= 1099511628211ULL;
            }
        }
        return h;
    };
    const WorldMap& m = reference();
    EXPECT_EQ(fnv(m.height), 0xf07c861100d83294ULL);
    EXPECT_EQ(fnv(m.drainage), 0xf868969f32bc077bULL);
    EXPECT_EQ(fnv(m.ridge), 0xc40c707a3728bee8ULL);
}

TEST_F(WorldMapTest, WorldSeedChangesTheWorld) {
    VistaParams p = small_world();
    p.world_seed += 1;
    EXPECT_FALSE(same_bits(build_world_map(p).height, reference().height));
}

TEST_F(WorldMapTest, StreamPowerCarvesADrainageNetwork) {
    // Uneroded, every texel drains only itself; after stream power, rivers
    // collect hundreds of texels and most of the land drains somewhere.
    StreamPowerState s = world_initial_state(small_world());
    const StreamPowerStep k = stream_power_step(small_world());
    for (int i = 0; i < 300; ++i) stream_power_iterate(s, k);
    const float largest = *std::max_element(s.area.begin(), s.area.end());
    EXPECT_GT(largest, 400.0F) << "no river collected a sizeable catchment";
    std::size_t routed = 0;
    std::size_t land = 0;
    for (std::size_t i = 0; i < s.area.size(); ++i) {
        if (s.uplift[i] < 0.0F) continue;
        ++land;
        if (s.inv_flow[i] > 0.0F) ++routed;
    }
    ASSERT_GT(land, 0U);
    EXPECT_GT(static_cast<float>(routed) / static_cast<float>(land), 0.9F)
        << "too many pits: depressions are not filling to their spill points";
}

TEST_F(WorldMapTest, BorderIsTheBaseLevel) {
    const WorldMap& m = reference();
    const std::uint32_t r = m.resolution;
    // Before the presentation smoothing the border is exactly 0; after it,
    // the border stays far below the ranges.
    for (std::uint32_t i = 0; i < r; ++i) {
        EXPECT_LT(m.height[i], 0.1F * m.max_height);
        EXPECT_LT(m.height[static_cast<std::size_t>(r - 1) * r + i], 0.1F * m.max_height);
    }
}

TEST_F(WorldMapTest, UpliftZeroGivesNoRanges) {
    VistaParams flat = small_world();
    flat.uplift = 0.0F;
    StreamPowerState s = world_initial_state(flat);
    for (const float u : s.uplift) EXPECT_LE(u, 0.0F);
}

TEST_F(WorldMapTest, CacheSharesOneBuildBetweenConcurrentCallers) {
    clear_world_map_cache();
    VistaParams p = small_world();
    p.stream_power_steps = 20;
    EXPECT_EQ(cached_world_map(p), nullptr);
    const std::shared_ptr<const WorldMap> a = world_map_for(p);
    ASSERT_TRUE(a);
    EXPECT_EQ(world_map_for(p), a);
    EXPECT_EQ(cached_world_map(p), a);

    // Callers racing on an uncached world (a GPU synth worker and CPU
    // tiles) all get the one build.
    VistaParams r = p;
    r.world_seed += 1;
    std::vector<std::future<std::shared_ptr<const WorldMap>>> racing;
    for (int i = 0; i < 4; ++i) {
        racing.push_back(std::async(std::launch::async, [r] { return world_map_for(r); }));
    }
    const std::shared_ptr<const WorldMap> first = racing.front().get();
    ASSERT_TRUE(first);
    for (std::size_t i = 1; i < racing.size(); ++i) EXPECT_EQ(racing[i].get(), first);

    // A caller waiting on another's build gives up as soon as it is
    // cancelled, without waiting for that build.
    VistaParams slow = p;
    slow.world_seed += 2;
    slow.world_resolution = 257;
    slow.stream_power_steps = 2000; // a few seconds
    std::atomic<bool> stop_builder{false};
    auto builder = std::async(std::launch::async, [&] { return world_map_for(slow, &stop_builder); });
    std::this_thread::sleep_for(std::chrono::milliseconds(200)); // the builder registers first
    std::atomic<bool> stop_waiter{false};
    auto waiter = std::async(std::launch::async, [&] { return world_map_for(slow, &stop_waiter); });
    stop_waiter = true;
    EXPECT_EQ(waiter.wait_for(std::chrono::seconds(1)), std::future_status::ready)
        << "a cancelled waiter must not wait for the other caller's build";
    EXPECT_EQ(waiter.get(), nullptr);
    stop_builder = true;
    EXPECT_EQ(builder.get(), nullptr);

    // A cancelled build leaves nothing behind.
    VistaParams q = p;
    q.world_seed += 3;
    std::atomic<bool> cancel{true};
    EXPECT_EQ(world_map_for(q, &cancel), nullptr);
    EXPECT_EQ(cached_world_map(q), nullptr);
    clear_world_map_cache();
}

} // namespace
