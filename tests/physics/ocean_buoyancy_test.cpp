// Buoyancy on the FFT ocean (ROADMAP R16.1): a box floats at its Archimedes
// draft on calm water, rides the waves of the CPU reference, runs
// deterministically, and the ocean clock is advanced once per physics tick.

#include <algorithm>
#include <cmath>
#include <cstdint>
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
namespace w = engine::water;
using engine::physics::PhysicsWorld;

constexpr float k_dt = PhysicsWorld::fixed_timestep;

class OceanBuoyancy : public ::testing::Test {
protected:
    void SetUp() override {
        auto wd = PhysicsWorld::create();
        ASSERT_OK(wd);
        world.emplace(std::move(*wd));
    }

    entt::entity place(const glm::vec3& pos) {
        const entt::entity e = registry.create();
        auto& t = registry.emplace<s::Transform>(e);
        t.local = glm::translate(glm::mat4(1.0F), pos);
        t.world = t.local;
        return e;
    }
    entt::entity add_ocean(float level, float amplitude) {
        const entt::entity e = place(glm::vec3(0.0F, level, 0.0F));
        s::Ocean o;
        o.wind_from_weather = false;
        o.amplitude = amplitude;
        o.resolution = 64;
        o.cascade_m = {200.0F, 40.0F, 8.0F};
        registry.emplace<s::Ocean>(e, o);
        return e;
    }
    // A 2 x 1 x 2 m box of `mass` kg with a matching hull.
    entt::entity add_box(const glm::vec3& pos, float mass) {
        const entt::entity b = place(pos);
        registry.emplace<s::Collider>(b, s::ColliderShape::box, glm::vec3(1.0F, 0.5F, 1.0F),
                                      glm::vec3(0.0F));
        auto& rb = registry.emplace<s::RigidBody>(b);
        rb.mass = mass;
        rb.linear_damping = 0.0F;
        rb.angular_damping = 0.0F;
        s::Buoyancy hull;
        hull.half_extents = glm::vec3(1.0F, 0.5F, 1.0F);
        registry.emplace<s::Buoyancy>(b, hull);
        return b;
    }
    void frames(int n) {
        for (int i = 0; i < n; ++i) {
            s::physics_system(registry, *world, k_dt);
            s::ocean_system(registry, k_dt);
        }
    }
    [[nodiscard]] glm::vec3 body_position(entt::entity e) const {
        return world->body_state(registry.get<s::RigidBody>(e).body)->position;
    }

    std::optional<PhysicsWorld> world;
    entt::registry              registry;
};

} // namespace

TEST_F(OceanBuoyancy, BoxFloatsAtItsArchimedesDraft) {
    // Calm water at y = 2: a 1000 kg box with a 4 m^2 footprint displaces its
    // weight at draft m / (rho A) = 1000 / (1025 * 4) = 0.2439 m.
    add_ocean(2.0F, 0.0F);
    const entt::entity box = add_box(glm::vec3(0.0F, 3.0F, 0.0F), 1000.0F);
    // Strong drag settles the heave (natural period ~1 s) within the run.
    registry.get<s::Buoyancy>(box).drag = 4.0F;
    frames(120 * 20);
    const float draft = 1000.0F / (1025.0F * 4.0F);
    const glm::vec3 p = body_position(box);
    EXPECT_NEAR(p.y, 2.0F - draft + 0.5F, 0.005F);
    EXPECT_NEAR(world->linear_velocity(registry.get<s::RigidBody>(box).body).y, 0.0F, 0.01F);
    // A box denser than water sinks.
    const entt::entity rock = add_box(glm::vec3(5.0F, 2.5F, 0.0F), 4500.0F);
    frames(120 * 3);
    EXPECT_LT(body_position(rock).y, 2.0F - 0.5F);
}

TEST_F(OceanBuoyancy, BoxRidesTheReferenceWaves) {
    // On waves the box's height follows the CPU reference's surface: its
    // centre stays within a fraction of the wave height of the surface's
    // draft line, and moves up and down over a wave period.
    const entt::entity ocean = add_ocean(0.0F, 1.0F);
    const entt::entity box = add_box(glm::vec3(0.0F, 0.5F, 0.0F), 1000.0F);
    frames(120 * 5);
    float lo = 1e9F;
    float hi = -1e9F;
    float worst = 0.0F;
    const float draft = 1000.0F / (1025.0F * 4.0F);
    for (int i = 0; i < 120 * 10; ++i) {
        frames(1);
        const glm::vec3 p = body_position(box);
        lo = std::min(lo, p.y);
        hi = std::max(hi, p.y);
        const std::optional<float> h = s::ocean_height_at(registry, glm::vec2(p.x, p.z));
        ASSERT_TRUE(h.has_value());
        worst = std::max(worst, std::abs(p.y - (*h - draft + 0.5F)));
    }
    EXPECT_GT(hi - lo, 0.2F);  // it bobs
    EXPECT_LT(worst, 0.6F);    // and stays on the surface (2 m hull averages short waves)
    // Every tick but the first found its surface prepared by the worker.
    const auto stats = registry.get<s::OceanRuntime>(ocean).prefetch->stats();
    EXPECT_EQ(stats.misses, 1U);
    EXPECT_EQ(stats.hits, 120U * 15U - 1U);
}

TEST_F(OceanBuoyancy, RunsAreDeterministic) {
    const auto run = [] {
        auto wd = PhysicsWorld::create();
        entt::registry r;
        const auto put = [&r](const glm::vec3& pos) {
            const entt::entity e = r.create();
            auto& t = r.emplace<s::Transform>(e);
            t.local = glm::translate(glm::mat4(1.0F), pos);
            t.world = t.local;
            return e;
        };
        s::Ocean o;
        o.wind_from_weather = false;
        o.resolution = 64;
        o.cascade_m = {200.0F, 40.0F, 8.0F};
        r.emplace<s::Ocean>(put(glm::vec3(0.0F)), o);
        const entt::entity b = put(glm::vec3(1.0F, 0.3F, -2.0F));
        r.emplace<s::Collider>(b, s::ColliderShape::box, glm::vec3(1.0F, 0.5F, 1.0F), glm::vec3(0.0F));
        r.emplace<s::RigidBody>(b).mass = 800.0F;
        r.emplace<s::Buoyancy>(b).half_extents = glm::vec3(1.0F, 0.5F, 1.0F);
        std::vector<glm::vec3> trace;
        for (int i = 0; i < 600; ++i) {
            s::physics_system(r, *wd, k_dt);
            s::ocean_system(r, k_dt);
            trace.push_back(wd->body_state(r.get<s::RigidBody>(b).body)->position);
        }
        return trace;
    };
    EXPECT_EQ(run(), run());
}

TEST_F(OceanBuoyancy, ClockAdvancesOncePerTick) {
    const entt::entity ocean = add_ocean(0.0F, 1.0F);
    // Without physics the scene tick drives the clock ...
    s::ocean_system(registry, 0.5F);
    EXPECT_DOUBLE_EQ(registry.get<s::OceanRuntime>(ocean).time_s, 0.5);
    // ... with physics the ticks do, and the scene tick does not add again.
    s::physics_system(registry, *world, 3.0F * k_dt);
    s::ocean_system(registry, 3.0F * k_dt);
    EXPECT_NEAR(registry.get<s::OceanRuntime>(ocean).time_s, 0.5 + 3.0 * k_dt, 1e-6);
    // The clock wraps at the repeat period (the surface is periodic in it).
    registry.get<s::OceanRuntime>(ocean).time_s = w::k_ocean_repeat_s - 0.25;
    s::ocean_system(registry, 0.5F);
    EXPECT_NEAR(registry.get<s::OceanRuntime>(ocean).time_s, 0.25, 1e-9);
}

namespace {

// One run of a floating box at frame time step `frame_dt` for `seconds`: the
// box's position after every fixed tick that ends a frame, keyed by the tick
// count, and the ocean clock against the simulated physics time.
struct FrameRateRun {
    std::vector<std::pair<int, glm::vec3>> by_tick;
    double max_clock_error = 0.0; // |wave time - ticks x k_dt|
    double max_draw_error = 0.0;  // |drawn wave time - (wave time + pending)|
    std::uint64_t misses = 0;
};

FrameRateRun run_at(float frame_dt, float seconds) {
    FrameRateRun out;
    auto wd = PhysicsWorld::create();
    entt::registry r;
    const auto put = [&r](const glm::vec3& pos) {
        const entt::entity e = r.create();
        auto& t = r.emplace<s::Transform>(e);
        t.local = glm::translate(glm::mat4(1.0F), pos);
        t.world = t.local;
        return e;
    };
    s::Ocean o;
    o.wind_from_weather = false;
    o.resolution = 64;
    o.cascade_m = {200.0F, 40.0F, 8.0F};
    const entt::entity ocean = put(glm::vec3(0.0F));
    r.emplace<s::Ocean>(ocean, o);
    const entt::entity b = put(glm::vec3(1.0F, 0.3F, -2.0F));
    r.emplace<s::Collider>(b, s::ColliderShape::box, glm::vec3(1.0F, 0.5F, 1.0F), glm::vec3(0.0F));
    r.emplace<s::RigidBody>(b).mass = 800.0F;
    r.emplace<s::Buoyancy>(b).half_extents = glm::vec3(1.0F, 0.5F, 1.0F);
    const int frames = static_cast<int>(std::lround(seconds / frame_dt));
    double simulated = 0.0; // frame time handed to physics
    for (int i = 0; i < frames; ++i) {
        s::physics_system(r, *wd, frame_dt);
        s::ocean_system(r, frame_dt);
        simulated += static_cast<double>(frame_dt);
        const int ticks = static_cast<int>(std::lround(
            (simulated - static_cast<double>(wd->pending_time())) / static_cast<double>(k_dt)));
        const s::OceanRuntime& rt = r.get<s::OceanRuntime>(ocean);
        out.max_clock_error = std::max(
            out.max_clock_error, std::abs(rt.time_s - static_cast<double>(ticks) * static_cast<double>(k_dt)));
        const auto frame = s::frame_ocean(r);
        out.max_draw_error = std::max(
            out.max_draw_error,
            std::abs(frame->time_s - (rt.time_s + static_cast<double>(wd->pending_time()))));
        out.by_tick.emplace_back(ticks, wd->body_state(r.get<s::RigidBody>(b).body)->position);
    }
    out.misses = r.get<s::OceanRuntime>(ocean).prefetch->stats().misses;
    return out;
}

} // namespace

// Review of #282: on a frame without a fixed tick the scene tick used to add
// the frame's dt to the wave time as well (waves ~17 % fast at 144 Hz, and
// buoyancy depending on the frame rate). Physics owns the clock while it
// runs: the wave time is the simulated physics time at any frame rate, and a
// floating box follows the same trajectory, tick for tick.
TEST(OceanClock, WaveTimeIsPhysicsTimeAtAnyFrameRate) {
    const FrameRateRun fixed = run_at(k_dt, 2.0F);
    for (const float frame_dt : {1.0F / 144.0F, 1.0F / 30.0F}) {
        const FrameRateRun run = run_at(frame_dt, 2.0F);
        EXPECT_LT(run.max_clock_error, 1e-9) << "frame dt " << frame_dt;
        // The waves are drawn at the frame's time (physics time plus the lead
        // not stepped yet), so they move smoothly at any refresh rate.
        EXPECT_LT(run.max_draw_error, 1e-6) << "frame dt " << frame_dt;
        // Every tick's surface was prepared ahead (only the first is not).
        EXPECT_LE(run.misses, 1U) << "frame dt " << frame_dt;
        // Tick for tick the same trajectory as at the physics rate.
        std::size_t compared = 0;
        for (const auto& [tick, pos] : run.by_tick) {
            if (tick == 0) continue;
            const auto& [want_tick, want] = fixed.by_tick[static_cast<std::size_t>(tick - 1)];
            ASSERT_EQ(want_tick, tick);
            ASSERT_EQ(pos, want) << "tick " << tick << ", frame dt " << frame_dt;
            ++compared;
        }
        EXPECT_GT(compared, 50U);
    }
}

// Waves are drawn at most one tick ahead of physics: after a hitch (a frame
// longer than PhysicsWorld::max_update_dt, whose backlog physics drops) and
// after a full-budget frame on top of a carried remainder (which can leave
// just over a tick pending), and never behind it.
TEST_F(OceanBuoyancy, DrawnWavesLeadPhysicsByAtMostATick) {
    const entt::entity ocean = add_ocean(0.0F, 1.0F);
    const auto lead = [&] { return registry.get<s::OceanRuntime>(ocean).render_lead_s; };
    for (const float dt : {0.5F, 0.6F * k_dt, PhysicsWorld::max_update_dt, 2.0F * PhysicsWorld::max_update_dt,
                           PhysicsWorld::max_update_dt + 0.9F * k_dt}) {
        s::physics_system(registry, *world, dt);
        EXPECT_GE(lead(), 0.0F) << "dt " << dt;
        EXPECT_LE(lead(), k_dt) << "dt " << dt;
        const auto frame = s::frame_ocean(registry);
        ASSERT_TRUE(frame.has_value());
        const double t = registry.get<s::OceanRuntime>(ocean).time_s;
        EXPECT_GE(frame->time_s, t);
        EXPECT_LE(frame->time_s, t + static_cast<double>(k_dt) + 1e-9) << "dt " << dt;
        s::ocean_system(registry, dt);
    }
    // The world's own pending time may exceed a tick right after a capped
    // full-budget frame; the clamp keeps the drawn lead within one.
    s::physics_system(registry, *world, 0.9F * k_dt);
    s::physics_system(registry, *world, PhysicsWorld::max_update_dt);
    EXPECT_LE(lead(), k_dt);
}

TEST_F(OceanBuoyancy, RepeatedQueriesShareOneSnapshot) {
    add_ocean(0.0F, 1.0F);
    const auto a = s::ocean_height_at(registry, glm::vec2(3.0F, 4.0F));
    const entt::entity ocean = s::find_ocean(registry);
    const auto* prepared = registry.get<s::OceanRuntime>(ocean).snapshot.get();
    const auto b = s::ocean_height_at(registry, glm::vec2(3.0F, 4.0F));
    ASSERT_TRUE(a && b);
    EXPECT_EQ(*a, *b);
    EXPECT_EQ(registry.get<s::OceanRuntime>(ocean).snapshot.get(), prepared);
    EXPECT_EQ(registry.get<s::OceanRuntime>(ocean).snapshot_reference,
              registry.get<s::OceanRuntime>(ocean).reference);
    // A new clock time prepares it again.
    s::ocean_system(registry, 0.25F);
    const auto c = s::ocean_height_at(registry, glm::vec2(3.0F, 4.0F));
    ASSERT_TRUE(c);
    EXPECT_EQ(registry.get<s::OceanRuntime>(ocean).snapshot->time_s(), 0.25);
}

TEST_F(OceanBuoyancy, HeightQueryAndFrameFollowTheComponent) {
    const entt::entity ocean = add_ocean(-3.0F, 0.0F);
    const std::optional<float> h = s::ocean_height_at(registry, glm::vec2(12.0F, -40.0F));
    ASSERT_TRUE(h.has_value());
    EXPECT_NEAR(*h, -3.0F, 1e-6F);
    auto frame = s::frame_ocean(registry);
    ASSERT_TRUE(frame.has_value());
    EXPECT_EQ(frame->sea_level, -3.0F);
    EXPECT_EQ(frame->surface.layout.resolution, 64U);
    registry.get<s::Ocean>(ocean).enabled = false;
    EXPECT_FALSE(s::frame_ocean(registry).has_value());
    EXPECT_FALSE(s::ocean_height_at(registry, glm::vec2(0.0F)).has_value());
}

TEST(OceanSurface, WindComesFromTheWeatherQuantised) {
    s::Ocean o;
    o.wind_from_weather = true;
    const auto p = s::ocean_surface(o, glm::vec2(7.13F, 90.4F));
    EXPECT_FLOAT_EQ(p.spectrum.wind_speed, 7.25F);
    EXPECT_NEAR(p.spectrum.wind_direction.x, 0.0F, 1e-6F);
    EXPECT_NEAR(p.spectrum.wind_direction.y, 1.0F, 1e-6F);
    o.wind_from_weather = false;
    o.wind_speed = 3.0F;
    EXPECT_FLOAT_EQ(s::ocean_surface(o, glm::vec2(7.13F, 90.4F)).spectrum.wind_speed, 3.0F);
    // Small changes of the weather's wind keep the same spectrum.
    o.wind_from_weather = true;
    EXPECT_TRUE(w::same_surface(s::ocean_surface(o, glm::vec2(7.13F, 90.4F)),
                                s::ocean_surface(o, glm::vec2(7.2F, 90.1F))));
}
