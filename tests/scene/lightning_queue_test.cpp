// weather.strike requests (R13.2) are runtime-only: they queue in the
// registry's context, create no entity, and so never reach a scene save or
// a Play snapshot (issue #259). Both consumers drain the queue: the
// precipitation runtime takes the requests (PrecipitationRuntime::
// collect_requests calls take_lightning_requests), and an application
// without one discards them each frame.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>

#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_io.hpp"
#include "engine/scene/scene_snapshot.hpp"
#include "engine/scene/weather_api.hpp"

namespace {

namespace s = engine::scene;

[[nodiscard]] std::size_t live_entities(const entt::registry& r) {
    std::size_t n = 0;
    for ([[maybe_unused]] const entt::entity e : r.view<entt::entity>()) ++n;
    return n;
}

void strike(entt::registry& r, std::uint32_t seed) {
    s::LightningRequest req;
    req.seed = seed;
    s::request_lightning(r, req);
}

TEST(LightningQueue, StrikesCreateNoEntities) {
    entt::registry r;
    (void)r.create(); // something already in the scene
    const std::size_t before = live_entities(r);
    for (std::uint32_t i = 1; i <= 5; ++i) strike(r, i);
    EXPECT_EQ(live_entities(r), before);
    EXPECT_EQ(s::pending_lightning_requests(r).size(), 5U);
}

// The runtime path: the requests come out in order, then the queue is empty
// and nothing was left behind.
TEST(LightningQueue, TakeReturnsTheRequestsInOrderAndEmptiesTheQueue) {
    entt::registry r;
    const std::size_t before = live_entities(r);
    for (std::uint32_t i = 1; i <= 4; ++i) strike(r, i * 10);
    const std::vector<s::LightningRequest> taken = s::take_lightning_requests(r);
    ASSERT_EQ(taken.size(), 4U);
    for (std::size_t i = 0; i < taken.size(); ++i) {
        EXPECT_EQ(taken[i].seed, static_cast<std::uint32_t>((i + 1) * 10));
    }
    EXPECT_TRUE(s::take_lightning_requests(r).empty());
    EXPECT_TRUE(s::pending_lightning_requests(r).empty());
    EXPECT_EQ(live_entities(r), before);
}

// The headless path: the requests are dropped, nothing left behind, and the
// next request still queues.
TEST(LightningQueue, DiscardDropsTheRequests) {
    entt::registry r;
    const std::size_t before = live_entities(r);
    for (std::uint32_t i = 1; i <= 3; ++i) strike(r, i);
    s::discard_lightning_requests(r);
    EXPECT_TRUE(s::pending_lightning_requests(r).empty());
    EXPECT_EQ(live_entities(r), before);
    strike(r, 9);
    ASSERT_EQ(s::pending_lightning_requests(r).size(), 1U);
    EXPECT_EQ(s::pending_lightning_requests(r)[0].seed, 9U);
}

TEST(LightningQueue, AnEmptyRegistryHasNothingToTake) {
    entt::registry r;
    EXPECT_TRUE(s::take_lightning_requests(r).empty());
    s::discard_lightning_requests(r);
    EXPECT_TRUE(s::pending_lightning_requests(r).empty());
}

// A scene saved, or captured for Play, with strikes pending holds no trace
// of them: the same entities, the same file.
TEST(LightningQueue, PendingStrikesAreNotSavedOrSnapshotted) {
    s::Scene scene;
    (void)scene.create_entity("lamp");
    const auto dir = std::filesystem::temp_directory_path() / "quat_lightning_queue_test";
    std::filesystem::create_directories(dir);
    ASSERT_TRUE(s::save_scene(scene, dir / "before.json").has_value());
    const std::size_t captured = s::capture_scene(scene).entities.size();

    for (std::uint32_t i = 1; i <= 3; ++i) strike(scene.registry(), i);
    ASSERT_EQ(s::pending_lightning_requests(scene.registry()).size(), 3U);
    EXPECT_EQ(s::capture_scene(scene).entities.size(), captured);
    ASSERT_TRUE(s::save_scene(scene, dir / "after.json").has_value());
    const auto read = [](const std::filesystem::path& p) {
        std::ifstream in(p);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    EXPECT_EQ(read(dir / "after.json"), read(dir / "before.json"));
    std::filesystem::remove_all(dir);
}

} // namespace
