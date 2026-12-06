// E8.4b3: entities with the derived Disabled tag (own or inherited
// Visibility.enabled == false) leave the simulation: physics bodies and
// characters are removed (and rebuilt when enabled again), behaviour trees
// do not tick.

#include <optional>
#include <utility>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/physics/physics_world.hpp"
#include "engine/scene/behavior.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;
using engine::physics::PhysicsWorld;

constexpr float k_dt = PhysicsWorld::fixed_timestep;

class DisabledSimulation : public ::testing::Test {
protected:
    void SetUp() override {
        auto w = PhysicsWorld::create();
        ASSERT_OK(w);
        world.emplace(std::move(*w));
    }

    entt::entity place(const glm::vec3& pos) {
        const entt::entity e = registry.create();
        auto& t = registry.emplace<s::Transform>(e);
        t.local = glm::translate(glm::mat4(1.0F), pos);
        t.world = t.local;
        return e;
    }
    entt::entity add_ball(const glm::vec3& pos) {
        const entt::entity b = place(pos);
        registry.emplace<s::Collider>(b, s::ColliderShape::sphere, glm::vec3(0.5F), glm::vec3(0.0F));
        registry.emplace<s::RigidBody>(b);
        return b;
    }
    void frames(int n) {
        for (int i = 0; i < n; ++i) {
            s::character_system(registry, *world, k_dt);
            s::physics_system(registry, *world, k_dt);
        }
    }

    std::optional<PhysicsWorld> world;
    entt::registry              registry;
};

TEST_F(DisabledSimulation, ADisabledBodyLeavesTheSimulationAndComesBack) {
    const entt::entity ball = add_ball({0.0F, 10.0F, 0.0F});
    frames(5);
    ASSERT_NE(registry.get<s::RigidBody>(ball).body, PhysicsWorld::invalid_body);
    ASSERT_EQ(world->owned_bodies().size(), 1U);

    registry.emplace<s::Disabled>(ball);
    frames(1);
    EXPECT_EQ(world->owned_bodies().size(), 0U);
    EXPECT_EQ(registry.get<s::RigidBody>(ball).body, PhysicsWorld::invalid_body);
    const float held = registry.get<s::Transform>(ball).world[3].y;
    frames(30);
    EXPECT_EQ(registry.get<s::Transform>(ball).world[3].y, held) << "no longer falls";
    EXPECT_EQ(world->owned_bodies().size(), 0U) << "and is not rebuilt while disabled";

    registry.remove<s::Disabled>(ball);
    frames(1);
    EXPECT_EQ(world->owned_bodies().size(), 1U) << "a fresh body at the current pose";
    frames(30);
    EXPECT_LT(registry.get<s::Transform>(ball).world[3].y, held) << "falls again";
}

TEST_F(DisabledSimulation, ADisabledCharacterIsRemovedAndRecreated) {
    const entt::entity c = place({0.0F, 1.0F, 0.0F});
    registry.emplace<s::CharacterController>(c);
    frames(3);
    ASSERT_EQ(world->owned_characters().size(), 1U);

    registry.emplace<s::Disabled>(c);
    frames(2);
    EXPECT_EQ(world->owned_characters().size(), 0U);
    EXPECT_EQ(registry.get<s::CharacterController>(c).character, PhysicsWorld::invalid_body);

    registry.remove<s::Disabled>(c);
    frames(2);
    EXPECT_EQ(world->owned_characters().size(), 1U);
}

TEST_F(DisabledSimulation, ADisabledBehaviourTreeDoesNotTick) {
    const entt::entity e = place({0.0F, 0.0F, 0.0F});
    s::BehaviorTree& bt = registry.emplace<s::BehaviorTree>(e);
    bt.source = R"({"type":"leaf","name":"wait","seconds":5})";
    bt.enabled = true;
    registry.emplace<s::Disabled>(e);
    s::bt_system(registry, 0.1F, s::BtWorld{});
    EXPECT_EQ(registry.get<s::BehaviorTree>(e).compiled, nullptr) << "not even compiled";

    registry.remove<s::Disabled>(e);
    s::bt_system(registry, 0.1F, s::BtWorld{});
    EXPECT_NE(registry.get<s::BehaviorTree>(e).compiled, nullptr);
}

} // namespace
