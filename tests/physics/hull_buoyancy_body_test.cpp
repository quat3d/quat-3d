// Hull buoyancy on rigid bodies (ROADMAP R16.2): the heave period matches
// the analytic one with and without added mass, a loaded hull (a constant
// load or a crate on deck) floats at the Archimedes draft of hull plus load
// whatever its added mass, a sphere floats at its analytic draft, the hull
// follows the collider or an explicit box, the runtime reports what the
// water does, and extreme hulls never go NaN.

#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/physics/physics_world.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/ocean.hpp"
#include "engine/scene/scene.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;
using engine::physics::PhysicsWorld;

constexpr float k_dt = PhysicsWorld::fixed_timestep;
constexpr float k_rho = 1025.0F;
constexpr float k_g = 9.81F;

struct Pool {
    Pool() {
        auto wd = PhysicsWorld::create();
        if (wd) world.emplace(std::move(*wd));
    }
    entt::entity place(const glm::vec3& pos) {
        const entt::entity e = registry.create();
        auto& t = registry.emplace<s::Transform>(e);
        t.local = glm::translate(glm::mat4(1.0F), pos);
        t.world = t.local;
        return e;
    }
    void add_ocean(float level, float amplitude) {
        const entt::entity e = place(glm::vec3(0.0F, level, 0.0F));
        s::Ocean o;
        o.wind_from_weather = false;
        o.amplitude = amplitude;
        o.resolution = 64;
        o.cascade_m = {200.0F, 40.0F, 8.0F};
        registry.emplace<s::Ocean>(e, o);
    }
    entt::entity add_body(const glm::vec3& pos, s::ColliderShape shape, const glm::vec3& half, float mass) {
        const entt::entity b = place(pos);
        registry.emplace<s::Collider>(b, shape, half, glm::vec3(0.0F));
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

// The heave period of a 2 x 1 x 2 m, 1000 kg box released 5 cm above its
// equilibrium on calm water, with every damping term off: from the times
// its centre falls through the equilibrium height.
float heave_period(float added_mass) {
    Pool p;
    p.add_ocean(0.0F, 0.0F);
    const float draft = 1000.0F / (k_rho * 4.0F);
    const float y_eq = 0.5F - draft;
    const entt::entity box = p.add_body(glm::vec3(0.0F, y_eq + 0.05F, 0.0F), s::ColliderShape::box,
                                        glm::vec3(1.0F, 0.5F, 1.0F), 1000.0F);
    auto& b = p.registry.get<s::Buoyancy>(box);
    b.pressure_drag = 0.0F;
    b.suction_drag = 0.0F;
    b.skin_friction = 0.0F;
    b.linear_drag = 0.0F;
    b.angular_drag = 0.0F;
    b.slamming = 0.0F; // water entry damps too (R16.3)
    b.added_mass = added_mass;
    std::vector<float> crossings;
    float prev = p.state(box).position.y;
    for (int i = 1; i <= 120 * 6; ++i) {
        p.frames(1);
        const float y = p.state(box).position.y;
        if (prev > y_eq && y <= y_eq) {
            const float f = (prev - y_eq) / (prev - y);
            crossings.push_back((static_cast<float>(i - 1) + f) * k_dt);
        }
        prev = y;
    }
    if (crossings.size() < 3) return 0.0F;
    return (crossings.back() - crossings.front()) / static_cast<float>(crossings.size() - 1);
}

} // namespace

TEST(HullBuoyancy, HeavePeriodMatchesTheAnalyticPeriodWithAddedMass) {
    // T = 2 pi sqrt((m + m_a) / (rho g A_wp)) with m_a = C_a rho V_sub = C_a m.
    const float k = k_rho * k_g * 4.0F;
    for (const float ca : {0.0F, 0.5F, 1.0F}) {
        const float want = 2.0F * std::numbers::pi_v<float> * std::sqrt(1000.0F * (1.0F + ca) / k);
        EXPECT_NEAR(heave_period(ca), want, 0.01F * want) << "C_a " << ca;
    }
}

// Review of #452: added mass first rescaled only the forces known before
// the step (water and gravity), so a load on the hull (contacts, joints,
// add_force) was carried as if (1 + m_a / M) times heavier: a 1000 kg hull
// with 500 kg on it at C_a = 0.5 floated 0.49 m deep instead of 0.37 m. The
// solver now carries the added mass: equilibrium is Archimedes' for hull
// plus load.
TEST(HullBuoyancy, LoadedHullFloatsAtTheArchimedesDraftOfHullAndLoad) {
    const float want_y = 0.5F - 1500.0F / (k_rho * 4.0F); // 2 x 2 m footprint
    for (const float ca : {0.5F, 1.5F}) {
        // A constant 500 kg load, pressing down through add_force.
        Pool p;
        p.add_ocean(0.0F, 0.0F);
        const entt::entity box = p.add_body(glm::vec3(0.0F, want_y, 0.0F), s::ColliderShape::box,
                                            glm::vec3(1.0F, 0.5F, 1.0F), 1000.0F);
        auto& b = p.registry.get<s::Buoyancy>(box);
        b.added_mass = ca;
        b.linear_drag = 10.0F;
        b.angular_drag = 10.0F;
        p.frames(1);
        p.world->add_force(p.registry.get<s::RigidBody>(box).body, glm::vec3(0.0F, -500.0F * k_g, 0.0F),
                           PhysicsWorld::max_force_duration);
        p.frames(120 * 8);
        EXPECT_NEAR(p.state(box).position.y, want_y, 0.004F) << "C_a " << ca;
        // Between steps the body reports its own mass and gravity factor.
        EXPECT_FLOAT_EQ(p.state(box).mass, 1000.0F);
        EXPECT_FLOAT_EQ(p.state(box).gravity_factor, 1.0F);
        EXPECT_NEAR(p.registry.get<s::BuoyancyRuntime>(box).added_mass, ca * 1500.0F, 0.01F * ca * 1500.0F);
    }
    // A 500 kg crate resting on deck (a contact, not a force).
    Pool p;
    p.add_ocean(0.0F, 0.0F);
    const entt::entity raft = p.add_body(glm::vec3(0.0F, want_y, 0.0F), s::ColliderShape::box,
                                         glm::vec3(1.0F, 0.5F, 1.0F), 1000.0F);
    auto& b = p.registry.get<s::Buoyancy>(raft);
    b.linear_drag = 10.0F;
    b.angular_drag = 10.0F;
    const entt::entity crate = p.place(glm::vec3(0.0F, want_y + 0.5F + 0.25F, 0.0F));
    p.registry.emplace<s::Collider>(crate, s::ColliderShape::box, glm::vec3(0.5F, 0.25F, 0.5F), glm::vec3(0.0F));
    p.registry.emplace<s::RigidBody>(crate).mass = 500.0F;
    p.frames(120 * 8);
    EXPECT_NEAR(p.state(raft).position.y, want_y, 0.004F);
    EXPECT_NEAR(p.state(crate).position.y, p.state(raft).position.y + 0.75F, 0.01F); // still on deck
}

TEST(HullBuoyancy, SphereFloatsAtItsAnalyticDraft) {
    // Half the density of sea water: the centre settles on the surface.
    Pool p;
    p.add_ocean(1.0F, 0.0F);
    const float r = 0.5F;
    const float mass = 0.5F * k_rho * 4.0F / 3.0F * std::numbers::pi_v<float> * r * r * r;
    const entt::entity ball = p.add_body(glm::vec3(0.0F, 1.6F, 0.0F), s::ColliderShape::sphere, glm::vec3(r), mass);
    auto& b = p.registry.get<s::Buoyancy>(ball);
    b.resolution_m = 0.1F;
    b.linear_drag = 4.0F; // settle the heave within the run
    p.frames(120 * 15);
    EXPECT_NEAR(p.state(ball).linear_velocity.y, 0.0F, 1e-3F);
    EXPECT_NEAR(p.state(ball).position.y, 1.0F, 0.01F);
    const auto& rt = p.registry.get<s::BuoyancyRuntime>(ball);
    EXPECT_NEAR(rt.forces.submerged_fraction, 0.5F, 0.01F);
    EXPECT_NEAR(rt.forces.centre_of_buoyancy.y, 1.0F - 3.0F / 8.0F * r, 0.01F); // a hemisphere's centroid
}

TEST(HullBuoyancy, ExplicitBoxHullOverridesTheCollider) {
    // A sphere collider with a 2 x 1 x 2 box hull floats at the box's draft.
    Pool p;
    p.add_ocean(0.0F, 0.0F);
    const entt::entity e = p.add_body(glm::vec3(0.0F, 0.6F, 0.0F), s::ColliderShape::sphere, glm::vec3(0.3F), 800.0F);
    auto& b = p.registry.get<s::Buoyancy>(e);
    b.hull = s::BuoyancyHull::box;
    b.half_extents = glm::vec3(1.0F, 0.5F, 1.0F);
    b.linear_drag = 10.0F; // settle the heave within the run
    b.angular_drag = 4.0F;
    p.frames(120 * 12);
    EXPECT_NEAR(p.state(e).linear_velocity.y, 0.0F, 1e-3F);
    EXPECT_NEAR(p.state(e).position.y, 0.5F - 800.0F / (k_rho * 4.0F), 0.005F);
    const auto& rt = p.registry.get<s::BuoyancyRuntime>(e);
    EXPECT_NEAR(rt.hull.volume, 4.0F, 1e-4F);
    EXPECT_NEAR(rt.forces.submerged_volume, 800.0F / k_rho, 0.005F);
    EXPECT_NEAR(rt.applied_force.y, 800.0F * k_g, 0.02F * 800.0F * k_g); // weight carried at rest
}

TEST(HullBuoyancy, HullFollowsTheColliderAndResolution) {
    Pool p;
    p.add_ocean(0.0F, 0.0F);
    const entt::entity e = p.add_body(glm::vec3(0.0F, 0.0F, 0.0F), s::ColliderShape::capsule,
                                      glm::vec3(0.4F, 1.0F, 0.4F), 300.0F);
    p.frames(1);
    const auto& rt = p.registry.get<s::BuoyancyRuntime>(e);
    const float want = std::numbers::pi_v<float> * 0.16F * (2.0F + 4.0F / 3.0F * 0.4F);
    EXPECT_NEAR(rt.hull.volume, want, 1e-4F);
    const std::size_t coarse = rt.hull.indices.size();
    p.registry.get<s::Buoyancy>(e).resolution_m = 0.1F;
    p.frames(1);
    EXPECT_GT(p.registry.get<s::BuoyancyRuntime>(e).hull.indices.size(), coarse);
}

TEST(HullBuoyancy, ExtremeHullsStayFinite) {
    // On waves: a speck, a fully submerged light float rising, a body high
    // above the water falling in, and a dense block sinking.
    Pool p;
    p.add_ocean(0.0F, 1.5F);
    std::vector<entt::entity> bodies;
    const entt::entity speck = p.add_body(glm::vec3(0.0F, 0.0F, 0.0F), s::ColliderShape::box, glm::vec3(0.01F), 0.0005F);
    p.registry.get<s::Buoyancy>(speck).resolution_m = 0.02F;
    bodies.push_back(speck);
    bodies.push_back(p.add_body(glm::vec3(5.0F, -8.0F, 0.0F), s::ColliderShape::sphere, glm::vec3(0.5F), 50.0F));
    bodies.push_back(p.add_body(glm::vec3(-5.0F, 30.0F, 0.0F), s::ColliderShape::capsule, glm::vec3(0.3F, 0.8F, 0.3F), 120.0F));
    bodies.push_back(p.add_body(glm::vec3(0.0F, 0.0F, 6.0F), s::ColliderShape::box, glm::vec3(0.5F), 9000.0F));
    for (int i = 0; i < 120 * 4; ++i) {
        p.frames(1);
        for (const entt::entity e : bodies) {
            const auto st = p.state(e);
            ASSERT_TRUE(std::isfinite(st.position.x) && std::isfinite(st.position.y) && std::isfinite(st.position.z))
                << "tick " << i;
            ASSERT_TRUE(std::isfinite(st.linear_velocity.y) && std::isfinite(st.angular_velocity.x)) << "tick " << i;
        }
    }
    EXPECT_GT(p.state(bodies[1]).position.y, -3.0F); // the light float rose
    EXPECT_LT(p.state(bodies[3]).position.y, -5.0F); // the dense block sank
    const auto& sunk = p.registry.get<s::BuoyancyRuntime>(bodies[3]);
    EXPECT_NEAR(sunk.forces.submerged_fraction, 1.0F, 1e-4F);
}
