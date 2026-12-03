// PhysicsWorld::set_added_mass (ROADMAP R16.2): for one step a body moves
// as if it carried the extra mass, with its weight unchanged, and gets its
// own mass properties back, bit for bit, right after.

#include <utility>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/physics/physics_world.hpp"
#include "support/expect_ok.hpp"

namespace {

using engine::physics::PhysicsWorld;

constexpr float k_dt = PhysicsWorld::fixed_timestep;

} // namespace

TEST(AddedMass, ScalesTheResponseForOneStepAndRestores) {
    auto created = PhysicsWorld::create();
    ASSERT_OK(created);
    PhysicsWorld world = std::move(*created);
    world.set_gravity(glm::vec3(0.0F, -10.0F, 0.0F));
    const std::uint32_t shape = world.create_box(glm::vec3(0.5F));
    PhysicsWorld::BodyParams params;
    params.shape = shape;
    params.position = glm::vec3(0.0F, 100.0F, 0.0F);
    params.mass = 200.0F;
    params.linear_damping = 0.0F;
    params.angular_damping = 0.0F;
    const std::uint32_t body = world.add_body(params);
    ASSERT_NE(body, PhysicsWorld::invalid_body);
    const PhysicsWorld::BodyState before = *world.body_state(body);

    // An added mass equal to the body's own: gravity alone accelerates
    // body plus water at g / 2 (the weight stays m g), and a force F at
    // F / (2 m); a spin torque at half the rate.
    const auto hook = [body](PhysicsWorld& w, float step) {
        w.set_added_mass(body, 200.0F);
        w.add_force(body, glm::vec3(400.0F, 0.0F, 0.0F), step);
        w.add_torque(body, glm::vec3(0.0F, 30.0F, 0.0F), step);
    };
    for (int i = 0; i < 120; ++i) world.update(k_dt, hook); // 1 s
    const PhysicsWorld::BodyState after = *world.body_state(body);
    EXPECT_NEAR(after.linear_velocity.y, -5.0F, 1e-3F);
    EXPECT_NEAR(after.linear_velocity.x, 1.0F, 1e-3F);
    // Spin: half of what the same torque gives the body alone.
    const float alone = 30.0F * before.inverse_inertia[1][1];
    EXPECT_NEAR(after.angular_velocity.y, 0.5F * alone, 1e-3F * alone);
    // Its own mass properties, exactly, between steps.
    EXPECT_EQ(after.mass, before.mass);
    EXPECT_EQ(after.gravity_factor, before.gravity_factor);
    for (int c = 0; c < 3; ++c) { // a spinning cube: the same isotropic tensor
        for (int r = 0; r < 3; ++r) EXPECT_NEAR(after.inverse_inertia[c][r], before.inverse_inertia[c][r], 1e-7F);
    }
    // Not renewed: free fall at g again.
    const float vy = after.linear_velocity.y;
    for (int i = 0; i < 60; ++i) world.update(k_dt); // 0.5 s
    EXPECT_NEAR(world.body_state(body)->linear_velocity.y, vy - 5.0F, 1e-3F);
    // A second call before the step replaces the first; junk sets nothing.
    world.update(k_dt, [body](PhysicsWorld& w, float) {
        w.set_added_mass(body, 1.0e6F);
        w.set_added_mass(body, 200.0F);
        w.set_added_mass(body, -5.0F);
        w.set_added_mass(PhysicsWorld::invalid_body, 10.0F);
    });
    EXPECT_EQ(world.body_state(body)->mass, before.mass);
    EXPECT_EQ(world.body_state(body)->gravity_factor, before.gravity_factor);
}
