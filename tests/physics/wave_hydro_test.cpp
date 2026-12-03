// Wave-relative hydrodynamics on rigid bodies (ROADMAP R16.3): a hull
// dropped onto calm water penetrates less with Kerner's slamming, a light
// float on waves moves with the water's orbital velocity when its drag is
// wave-relative.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <span>
#include <utility>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/physics/physics_world.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/ocean.hpp"
#include "engine/scene/scene.hpp"

namespace {

namespace s = engine::scene;
using engine::physics::PhysicsWorld;

constexpr float k_dt = PhysicsWorld::fixed_timestep;

struct Sea {
    explicit Sea(float amplitude) {
        auto wd = PhysicsWorld::create();
        if (wd) world.emplace(std::move(*wd));
        const entt::entity e = place(glm::vec3(0.0F));
        s::Ocean o;
        o.wind_from_weather = false;
        o.amplitude = amplitude;
        o.wind_speed = 12.0F;
        o.resolution = 64;
        o.cascade_m = {200.0F, 40.0F, 8.0F};
        registry.emplace<s::Ocean>(e, o);
    }
    entt::entity place(const glm::vec3& pos) {
        const entt::entity e = registry.create();
        auto& t = registry.emplace<s::Transform>(e);
        t.local = glm::translate(glm::mat4(1.0F), pos);
        t.world = t.local;
        return e;
    }
    entt::entity add_box(const glm::vec3& pos, const glm::vec3& half, float mass) {
        const entt::entity b = place(pos);
        registry.emplace<s::Collider>(b, s::ColliderShape::box, half, glm::vec3(0.0F));
        auto& rb = registry.emplace<s::RigidBody>(b);
        rb.mass = mass;
        rb.linear_damping = 0.0F;
        rb.angular_damping = 0.0F;
        registry.emplace<s::Buoyancy>(b);
        return b;
    }
    void frames(int n) {
        for (int i = 0; i < n; ++i) {
            s::physics_system(registry, *world, k_dt);
            s::ocean_system(registry, k_dt);
        }
    }
    [[nodiscard]] PhysicsWorld::BodyState state(entt::entity e) const {
        return *world->body_state(registry.get<s::RigidBody>(e).body);
    }

    std::optional<PhysicsWorld> world;
    entt::registry              registry;
};

// The deepest the centre of a 2 x 1 x 2 m, 1000 kg box goes after falling
// 1 m onto calm water.
float deepest_after_drop(float slamming) {
    Sea sea(0.0F);
    const entt::entity box = sea.add_box(glm::vec3(0.0F, 1.5F, 0.0F), glm::vec3(1.0F, 0.5F, 1.0F), 1000.0F);
    sea.registry.get<s::Buoyancy>(box).slamming = slamming;
    float deepest = 1e9F;
    for (int i = 0; i < 120 * 3; ++i) {
        sea.frames(1);
        deepest = std::min(deepest, sea.state(box).position.y);
    }
    return deepest;
}

// How far a light float's horizontal velocity strays from the water's
// orbital velocity under it, over 8 s of waves: RMS(v - u) / RMS(u). The
// hydrostatic slope forces alone already move it with the waves; drag
// through the moving water ties it closer.
float strays_from_the_water(bool wave_relative) {
    Sea sea(1.0F);
    // A light float with bluff faces: drag matters, as for flotsam.
    const entt::entity buoy = sea.add_box(glm::vec3(0.0F, 0.0F, 0.0F), glm::vec3(0.3F), 20.0F);
    auto& b = sea.registry.get<s::Buoyancy>(buoy);
    b.wave_relative = wave_relative;
    b.pressure_drag = 2.0F;
    sea.frames(120 * 2);
    double diff = 0.0;
    double water = 0.0;
    for (int i = 0; i < 120 * 8; ++i) {
        sea.frames(1);
        const auto st = sea.state(buoy);
        // The water under it, whether or not the drag used it: sampled
        // from the same reference (ocean.velocity's query).
        const glm::vec2 xz(st.position.x, st.position.z);
        const glm::vec3 u = s::ocean_velocities_at(sea.registry, std::span(&xz, 1))->front();
        const glm::vec2 d = glm::vec2(st.linear_velocity.x, st.linear_velocity.z) - glm::vec2(u.x, u.z);
        diff += static_cast<double>(glm::dot(d, d));
        water += static_cast<double>(u.x) * u.x + static_cast<double>(u.z) * u.z;
    }
    return static_cast<float>(std::sqrt(diff / (water + 1e-30)));
}

} // namespace

TEST(WaveHydro, SlammingStiffensAWaterEntry) {
    const float soft = deepest_after_drop(0.0F);
    const float stiff = deepest_after_drop(1.0F);
    std::printf("deepest: no slamming %.4f, slamming %.4f\n", static_cast<double>(soft), static_cast<double>(stiff));
    EXPECT_GT(stiff, soft + 0.05F);
}

TEST(WaveHydro, AWaveRelativeFloatMovesWithTheWater) {
    const float with = strays_from_the_water(true);
    const float without = strays_from_the_water(false);
    std::printf("RMS(v - u) / RMS(u): wave-relative %.3f, still water %.3f\n", static_cast<double>(with),
                static_cast<double>(without));
    EXPECT_LT(with, 0.6F * without);
}

// R16.3: a hull moving through the water leaves foam stamps along its
// waterline in the frame the renderer draws; none with wake_foam 0, none
// once physics stopped floating it (stale), none for a hull at rest.
TEST(WaveHydro, MovingHullsStampFoamForTheFrame) {
    Sea sea(0.0F);
    const entt::entity boat = sea.add_box(glm::vec3(0.0F, 0.25F, 0.0F), glm::vec3(2.0F, 0.5F, 1.0F), 1500.0F);
    sea.frames(120); // settle on calm water
    EXPECT_TRUE(s::frame_ocean(sea.registry)->wake.empty()) << "at rest: no churn";
    sea.world->set_linear_velocity(sea.registry.get<s::RigidBody>(boat).body, glm::vec3(3.0F, 0.0F, 0.0F));
    sea.frames(2);
    const auto frame = s::frame_ocean(sea.registry);
    ASSERT_TRUE(frame.has_value());
    ASSERT_FALSE(frame->wake.empty());
    ASSERT_EQ(frame->wake.bodies.size(), 1U);
    // The stamps ring the hull at its waterline: within its footprint plus
    // their half width.
    const glm::vec3 p = sea.state(boat).position;
    const glm::vec4 b = frame->wake.bodies[0].bounds;
    EXPECT_GT(b.x, p.x - 3.5F);
    EXPECT_LT(b.z, p.x + 3.5F);
    EXPECT_GT(b.y, p.z - 2.5F);
    EXPECT_LT(b.w, p.z + 2.5F);
    for (const auto& seg : frame->wake.segments) {
        EXPECT_FLOAT_EQ(seg.k.z, 1.0F); // ~3 m/s through the water: full churn
    }
    // A steady slow drift churns in proportion: (1 - 0.25) / 1.75 at 1 m/s
    // (held for a while so the jump from 3 m/s no longer slams).
    for (int f = 0; f < 30; ++f) {
        sea.world->set_linear_velocity(sea.registry.get<s::RigidBody>(boat).body, glm::vec3(1.0F, 0.0F, 0.0F));
        sea.frames(1);
    }
    const auto slow = s::frame_ocean(sea.registry);
    ASSERT_FALSE(slow->wake.empty());
    EXPECT_NEAR(slow->wake.segments.front().k.z, 0.75F / 1.75F, 0.05F);
    // wake_foam above 1 is a gain the surface applies after the map: the
    // stamps keep their churn (scaling them would saturate this drift at 1).
    for (auto [e, o] : sea.registry.view<s::Ocean>().each()) o.wake_foam = 3.0F;
    const auto gained = s::frame_ocean(sea.registry);
    for (auto [e, o] : sea.registry.view<s::Ocean>().each()) o.wake_foam = 1.0F;
    ASSERT_EQ(gained->wake.segments.size(), slow->wake.segments.size());
    for (std::size_t i = 0; i < slow->wake.segments.size(); ++i) {
        EXPECT_EQ(gained->wake.segments[i].k.z, slow->wake.segments[i].k.z);
    }
    sea.world->set_linear_velocity(sea.registry.get<s::RigidBody>(boat).body, glm::vec3(3.0F, 0.0F, 0.0F));
    sea.frames(1);
    // wake_foam 0: no stamps.
    for (auto [e, o] : sea.registry.view<s::Ocean>().each()) o.wake_foam = 0.0F;
    EXPECT_TRUE(s::frame_ocean(sea.registry)->wake.empty());
    for (auto [e, o] : sea.registry.view<s::Ocean>().each()) o.wake_foam = 1.0F;
    EXPECT_FALSE(s::frame_ocean(sea.registry)->wake.empty());
    // Physics stops (edit mode): the clock moves on, the stamps go stale.
    s::ocean_system(sea.registry, 0.5F);
    EXPECT_TRUE(s::frame_ocean(sea.registry)->wake.empty());
}
