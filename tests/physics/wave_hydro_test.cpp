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
