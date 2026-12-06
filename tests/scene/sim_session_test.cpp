// The simulation session of a playing scene (ROADMAP G21.0,
// docs/design/rts.md §4.1, §11): starting from a sim_world component, the
// mirror entities and their interpolated transforms, and the codec.

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/sim_api.hpp"
#include "engine/scene/sim_session.hpp"

namespace {

namespace s = engine::scene;
using nlohmann::json;

TEST(SimSession, StartsOnlyWithASimWorldComponent) {
    s::Scene scene;
    EXPECT_FALSE(s::start_sim_if_configured(scene.registry()));
    EXPECT_EQ(s::find_sim_session(scene.registry()), nullptr);
    const entt::entity e = scene.create_entity("rules");
    scene.registry().emplace<s::SimWorldSettings>(e, s::SimWorldSettings{.seed = 42, .tick_hz = 30});
    ASSERT_TRUE(s::start_sim_if_configured(scene.registry()));
    const s::SimSession* session = s::find_sim_session(scene.registry());
    ASSERT_NE(session, nullptr);
    EXPECT_EQ(session->world().tick_hz(), 30U);
    EXPECT_EQ(session->world().seed(), 42U);
    s::stop_sim_session(scene.registry());
    EXPECT_EQ(s::find_sim_session(scene.registry()), nullptr);
}

// Transforms are interpolated between the poses before and after the last
// tick, by the scheduler's alpha; the sim's ground plane is world X / Z and
// a facing of a is a yaw of -a about +Y.
TEST(SimSession, MirrorsUnitsAndInterpolatesTheirTransforms) {
    s::Scene scene;
    s::SimSession& session = s::start_sim_session(scene.registry(), {.seed = 1, .tick_hz = 20});
    ASSERT_TRUE(s::units_spawn(scene.registry(), {{"def", "jeep"}, {"positions", {{0, 0}}}, {"facing_deg", 90}}));
    session.run_ticks(scene.registry(), 1);
    ASSERT_EQ(session.world().units().size(), 1U);
    const entt::entity e = session.entity_of(engine::sim::SimId{1});
    ASSERT_NE(e, entt::entity{entt::null});
    // Drive it at 2 m/s along +X (a test pokes the state; games use commands).
    session.world().units().vel[0] = {engine::sim::Fix32::from_int(2), engine::sim::Fix32::zero()};
    session.run_ticks(scene.registry(), 1); // moves 2 * dt = 0.1 m
    const auto& pose = scene.registry().get<s::SimPose>(e);
    EXPECT_FLOAT_EQ(pose.prev.x, 0.0F);
    EXPECT_NEAR(pose.curr.x, 0.1F, 1e-4F);
    session.frame(scene.registry(), 25000); // half a tick: no tick runs, alpha 1/2
    const glm::mat4& t = scene.registry().get<s::Transform>(e).world;
    EXPECT_NEAR(t[3].x, 0.05F, 1e-4F);
    EXPECT_FLOAT_EQ(t[3].y, 0.0F);
    // Yaw -90° about +Y turns local +X to world +Z: the facing direction.
    const glm::vec3 forward = glm::vec3(t * glm::vec4(1.0F, 0.0F, 0.0F, 0.0F));
    EXPECT_NEAR(forward.z, 1.0F, 1e-5F);
    EXPECT_NEAR(forward.x, 0.0F, 1e-5F);
    s::stop_sim_session(scene.registry());
    EXPECT_FALSE(scene.registry().valid(e));
}

// The session's sim state does not depend on the frame rate driving it:
// 60 and 144 fps frames reach the same state at every tick.
TEST(SimSession, FrameRateDoesNotChangeTheSimulation) {
    auto run = [](std::int64_t frame_us) {
        s::Scene scene;
        s::SimSession& session = s::start_sim_session(scene.registry(), {.seed = 9, .tick_hz = 20});
        EXPECT_TRUE(s::units_spawn(scene.registry(),
                                   {{"def", "a"}, {"grid", {{"origin", {0, 0}}, {"cols", 5}, {"rows", 5}}}}));
        std::vector<std::uint64_t> hashes;
        while (session.world().tick() < 60U) {
            const std::uint32_t before = session.world().tick();
            session.frame(scene.registry(), frame_us);
            if (session.world().tick() != before) hashes.push_back(session.world().hash());
        }
        return hashes;
    };
    EXPECT_EQ(run(16667), run(6944));
}

TEST(SimSession, CodecRoundTripsAndAllowsOnePerScene) {
    const s::ComponentCodec* codec = s::component_registry().find("sim_world");
    ASSERT_NE(codec, nullptr);
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity a = scene.create_entity("a");
    ASSERT_TRUE(codec->apply(r, a, json{{"seed", 123456789012345}, {"tick_hz", 30}}, true));
    EXPECT_EQ(r.get<s::SimWorldSettings>(a).seed, 123456789012345ULL);
    EXPECT_EQ(codec->encode(r, a, {}), (json{{"seed", 123456789012345}, {"tick_hz", 30}}));
    const auto bad_rate = codec->apply(r, a, json{{"tick_hz", 0}}, true);
    ASSERT_FALSE(bad_rate);
    EXPECT_NE(bad_rate.error().message.find("sim_world.tick_hz"), std::string::npos) << bad_rate.error().message;
    // The map path (G21.0b): round-trips, is left out when empty, and must be a .rtsmap.
    ASSERT_TRUE(codec->apply(r, a, json{{"map", "maps/skirmish.rtsmap"}}, true));
    EXPECT_EQ(r.get<s::SimWorldSettings>(a).map, "maps/skirmish.rtsmap");
    EXPECT_EQ(codec->encode(r, a, {})["map"], "maps/skirmish.rtsmap");
    const auto bad_map = codec->apply(r, a, json{{"map", "maps/skirmish.json"}}, true);
    ASSERT_FALSE(bad_map);
    EXPECT_NE(bad_map.error().message.find("sim_world.map"), std::string::npos) << bad_map.error().message;
    ASSERT_TRUE(codec->apply(r, a, json{{"map", ""}}, true));
    EXPECT_FALSE(codec->encode(r, a, {}).contains("map"));
    const entt::entity b = scene.create_entity("b");
    const auto second = codec->apply(r, b, json::object(), true);
    ASSERT_FALSE(second);
    EXPECT_NE(second.error().message.find("already has one"), std::string::npos);
}

} // namespace
