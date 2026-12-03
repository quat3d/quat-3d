// Hull buoyancy (ROADMAP R16.2): generated hulls enclose their analytic
// volumes, the per-triangle hydrostatic integral is Archimedes' force through
// the centre of buoyancy on calm water at any pose, drag opposes motion and
// never reverses it, and degenerate inputs give no forces (never NaN).

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include "engine/water/hull_buoyancy.hpp"

namespace {

namespace w = engine::water;

constexpr float k_rho = 1025.0F;
constexpr float k_g = 9.81F;
constexpr float k_pi = std::numbers::pi_v<float>;

// Depths below a calm surface at world y = `level`.
w::HullForces calm(const w::HullMesh& mesh, w::HullBody body, float level, w::HullScratch& scratch,
                   const w::HullCoefficients& k = {}) {
    w::hull_offsets(mesh, body.rotation, scratch);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        scratch.depth[i] = level - (body.position.y + scratch.offsets[i].y);
    }
    return w::hull_forces(mesh, body, w::HullWater{k_rho, k_g, 1.19e-6F}, k, 1.0F / 120.0F, scratch);
}

w::HullBody at(glm::vec3 p, glm::quat r = glm::quat(1.0F, 0.0F, 0.0F, 0.0F)) {
    w::HullBody b;
    b.position = p;
    b.rotation = r;
    return b;
}

glm::vec3 area_vector_sum(const w::HullMesh& m) {
    glm::vec3 s(0.0F);
    for (std::size_t t = 0; t < m.indices.size(); t += 3) {
        const glm::vec3 a = m.vertices[m.indices[t]];
        s += glm::cross(m.vertices[m.indices[t + 1]] - a, m.vertices[m.indices[t + 2]] - a);
    }
    return s;
}

} // namespace

TEST(HullMesh, BoxSphereAndCapsuleEncloseTheirVolumes) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 2.0F), 0.3F);
    EXPECT_NEAR(box.volume, 8.0F, 1e-4F);
    EXPECT_NEAR(box.area, 2.0F * (2.0F * 1.0F + 1.0F * 4.0F + 2.0F * 4.0F), 1e-3F);
    EXPECT_FLOAT_EQ(box.length, 4.0F);
    EXPECT_LT(glm::length(area_vector_sum(box)), 1e-3F); // closed
    const w::HullMesh ball = w::hull_sphere(0.75F, 0.2F);
    EXPECT_NEAR(ball.volume, 4.0F / 3.0F * k_pi * 0.421875F, 1e-5F);
    EXPECT_LT(glm::length(area_vector_sum(ball)), 1e-3F);
    const w::HullMesh pill = w::hull_capsule(1.0F, 0.5F, 0.25F);
    EXPECT_NEAR(pill.volume, k_pi * 0.25F * (2.0F + 4.0F / 3.0F * 0.5F), 1e-4F);
    EXPECT_NEAR(pill.length, 3.0F, 0.01F);
    EXPECT_LT(glm::length(area_vector_sum(pill)), 1e-3F);
    // Edges no longer than asked (the box grid is exact).
    for (std::size_t t = 0; t < box.indices.size(); t += 3) {
        const glm::vec3 a = box.vertices[box.indices[t]];
        const glm::vec3 b = box.vertices[box.indices[t + 1]];
        EXPECT_LE(glm::length(a - b), 0.3F * std::sqrt(2.0F) + 1e-4F);
    }
}

TEST(HullMesh, TriangleBudgetCoarsensFineRequests) {
    EXPECT_LE(w::hull_box(glm::vec3(50.0F), 0.01F).indices.size() / 3, w::k_max_hull_triangles);
    EXPECT_LE(w::hull_capsule(40.0F, 10.0F, 0.01F).indices.size() / 3, w::k_max_hull_triangles);
    // Tiny shapes and junk edge lengths still give closed hulls.
    const w::HullMesh tiny = w::hull_sphere(1e-3F, std::nanf(""));
    EXPECT_GT(tiny.volume, 0.0F);
    EXPECT_GT(w::hull_box(glm::vec3(0.0F), -1.0F).volume, 0.0F);
}

TEST(HullForces, CalmWaterGivesArchimedesForceThroughTheCentreOfBuoyancy) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.25F);
    w::HullScratch scratch;
    // Level: draft 0.3 m of a 2 x 1 x 2 box -> 1.2 m^3 below the surface.
    const w::HullForces level = calm(box, at(glm::vec3(3.0F, 0.2F, -7.0F)), 0.0F, scratch);
    ASSERT_TRUE(level.valid);
    EXPECT_NEAR(level.submerged_volume, 1.2F, 1e-4F);
    EXPECT_NEAR(level.hydrostatic_force.y, k_rho * k_g * 1.2F, 0.5F);
    EXPECT_NEAR(level.hydrostatic_force.x, 0.0F, 0.05F);
    EXPECT_NEAR(level.hydrostatic_force.z, 0.0F, 0.05F);
    EXPECT_LT(glm::length(level.hydrostatic_torque), 0.5F);
    EXPECT_NEAR(level.centre_of_buoyancy.y, 0.2F - 0.5F + 0.15F, 1e-4F);
    EXPECT_NEAR(level.wetted_area, 4.0F + 4.0F * 2.0F * 0.3F, 1e-3F);
    EXPECT_NEAR(level.submerged_fraction, 1.2F / 4.0F, 1e-5F);
    // Any pose: the force is vertical, rho g V, and acts through the
    // submerged volume's centroid (two independent integrals agree).
    const glm::quat tilts[] = {glm::angleAxis(0.4F, glm::normalize(glm::vec3(1.0F, 0.2F, 0.3F))),
                               glm::angleAxis(1.1F, glm::normalize(glm::vec3(-0.3F, 0.5F, 1.0F))),
                               glm::angleAxis(2.9F, glm::vec3(0.0F, 0.0F, 1.0F))};
    for (const glm::quat& q : tilts) {
        for (const float y : {-0.9F, -0.3F, 0.1F, 0.6F}) {
            const w::HullForces f = calm(box, at(glm::vec3(0.5F, y, 1.0F), q), 0.0F, scratch);
            ASSERT_TRUE(f.valid);
            const float weight = k_rho * k_g * f.submerged_volume;
            EXPECT_NEAR(f.hydrostatic_force.y, weight, 2e-4F * weight + 0.5F) << "y " << y;
            EXPECT_NEAR(glm::length(glm::vec2(f.hydrostatic_force.x, f.hydrostatic_force.z)), 0.0F,
                        1e-4F * weight + 0.5F);
            const glm::vec3 arm = f.centre_of_buoyancy - glm::vec3(0.5F, y, 1.0F);
            const glm::vec3 want = glm::cross(arm, f.hydrostatic_force);
            EXPECT_LT(glm::length(f.hydrostatic_torque - want), 2e-4F * weight + 0.5F) << "y " << y;
        }
    }
}

// The righting moment of a heeled box on calm water against the wall-sided
// formula (exact while neither the deck edge immerses nor the bottom
// emerges): GZ = sin(phi) (GM + BM tan^2(phi) / 2), with KB = T / 2,
// BM = B^2 / (12 T) and G at the box centre (KG = half the depth). The box
// heels about the waterline's centre line, which keeps its displacement.
TEST(HullForces, HeeledBoxRightingMomentMatchesTheWallSidedFormula) {
    const glm::vec3 half(1.0F, 0.5F, 1.5F); // beam 2 m (x), depth 1 m, length 3 m (z)
    const float draft = 0.3F;
    const w::HullMesh box = w::hull_box(half, 0.1F);
    const float beam = 2.0F * half.x;
    const float volume = beam * 2.0F * half.z * draft;
    const float kb = 0.5F * draft;
    const float bm = beam * beam / (12.0F * draft);
    const float gm = kb + bm - half.y;
    ASSERT_GT(gm, 0.0F);
    w::HullScratch scratch;
    for (const float deg : {2.0F, 5.0F, 10.0F, 15.0F}) {
        const float phi = glm::radians(deg);
        ASSERT_LT(std::tan(phi), draft / half.x); // the bottom stays wet
        const glm::quat q = glm::angleAxis(phi, glm::vec3(0.0F, 0.0F, 1.0F));
        // The centre sits half.y - draft above the waterline point it turns about.
        const glm::vec3 centre = q * glm::vec3(0.0F, half.y - draft, 0.0F);
        const w::HullForces f = calm(box, at(centre, q), 0.0F, scratch);
        ASSERT_TRUE(f.valid);
        const float t = std::tan(phi);
        const float gz = std::sin(phi) * (gm + 0.5F * bm * t * t);
        const float want = k_rho * k_g * volume * gz;
        EXPECT_NEAR(f.submerged_volume, volume, 1e-4F) << deg << " deg";
        // Restoring: the moment turns the box back (about -z for a +z heel).
        EXPECT_NEAR(f.hydrostatic_torque.z, -want, 0.002F * want + 1.0F) << deg << " deg";
        EXPECT_NEAR(f.hydrostatic_torque.x, 0.0F, 0.5F);
        EXPECT_NEAR(f.hydrostatic_torque.y, 0.0F, 0.5F);
    }
}

// A rotated box partly in the water, twice with fresh buffers: the same
// forces and moments to the bit (fixed triangle order, no contraction).
TEST(HullForces, RotatedBoxGivesBitIdenticalResults) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.2F, 0.4F, 0.7F), 0.2F);
    w::HullBody b = at(glm::vec3(0.3F, 0.1F, -1.7F),
                       glm::angleAxis(0.83F, glm::normalize(glm::vec3(0.4F, 1.0F, -0.6F))));
    b.mass = 600.0F;
    b.inverse_inertia = glm::mat3(1.0F / 150.0F);
    b.linear_velocity = glm::vec3(0.7F, -0.4F, 0.2F);
    b.angular_velocity = glm::vec3(-0.3F, 0.5F, 0.9F);
    const auto run = [&] {
        w::HullScratch scratch;
        return calm(box, b, 0.05F, scratch);
    };
    const w::HullForces a = run();
    const w::HullForces c = run();
    ASSERT_GT(a.submerged_fraction, 0.1F);
    ASSERT_LT(a.submerged_fraction, 0.9F);
    EXPECT_EQ(a.hydrostatic_force, c.hydrostatic_force);
    EXPECT_EQ(a.hydrostatic_torque, c.hydrostatic_torque);
    EXPECT_EQ(a.drag_force, c.drag_force);
    EXPECT_EQ(a.drag_torque, c.drag_torque);
    EXPECT_EQ(a.submerged_volume, c.submerged_volume);
    EXPECT_EQ(a.centre_of_buoyancy, c.centre_of_buoyancy);
}

TEST(HullForces, SphereCapMatchesTheAnalyticVolume) {
    const float r = 0.8F;
    const w::HullMesh ball = w::hull_sphere(r, 0.1F);
    w::HullScratch scratch;
    for (const float h : {0.2F, 0.8F, 1.3F}) { // submerged height of the cap
        const w::HullForces f = calm(ball, at(glm::vec3(0.0F, r - h, 0.0F)), 0.0F, scratch);
        const float want = k_pi * h * h * (3.0F * r - h) / 3.0F;
        EXPECT_NEAR(f.submerged_volume, want, 0.01F * want) << "h " << h;
        EXPECT_NEAR(f.hydrostatic_force.y, k_rho * k_g * f.submerged_volume, 1e-3F * k_rho * k_g * want);
    }
}

TEST(HullForces, FullySubmergedAndDryEdgeCases) {
    const w::HullMesh box = w::hull_box(glm::vec3(0.5F), 0.5F);
    w::HullScratch scratch;
    const glm::quat q = glm::angleAxis(0.7F, glm::normalize(glm::vec3(1.0F, 1.0F, 0.0F)));
    const w::HullForces deep = calm(box, at(glm::vec3(0.0F, -20.0F, 0.0F), q), 0.0F, scratch);
    EXPECT_NEAR(deep.submerged_fraction, 1.0F, 1e-5F);
    EXPECT_NEAR(deep.hydrostatic_force.y, k_rho * k_g, 0.5F);
    EXPECT_LT(glm::length(deep.hydrostatic_torque), 0.5F);
    const w::HullForces dry = calm(box, at(glm::vec3(0.0F, 20.0F, 0.0F), q), 0.0F, scratch);
    EXPECT_EQ(dry.hydrostatic_force, glm::vec3(0.0F));
    EXPECT_EQ(dry.submerged_volume, 0.0F);
    EXPECT_EQ(dry.centre_of_buoyancy, glm::vec3(0.0F, 20.0F, 0.0F));
    // A vertex exactly on the surface, a face exactly on it, a speck.
    const w::HullForces touching = calm(box, at(glm::vec3(0.0F, 0.5F, 0.0F)), 0.0F, scratch);
    EXPECT_EQ(touching.submerged_volume, 0.0F);
    const w::HullMesh speck = w::hull_box(glm::vec3(1e-4F), 1.0F);
    const w::HullForces s = calm(speck, at(glm::vec3(0.0F, 0.0F, 0.0F), q), 0.0F, scratch);
    EXPECT_TRUE(std::isfinite(s.hydrostatic_force.y) && std::isfinite(s.centre_of_buoyancy.y));
    EXPECT_GE(s.hydrostatic_force.y, 0.0F);
    // Non-finite input: no forces at all.
    w::hull_offsets(box, q, scratch);
    scratch.depth.assign(box.vertices.size(), 0.1F);
    scratch.depth[3] = std::nanf("");
    const w::HullForces bad = w::hull_forces(box, at(glm::vec3(0.0F)), w::HullWater{}, {}, 1.0F / 120.0F, scratch);
    EXPECT_FALSE(bad.valid);
    EXPECT_EQ(bad.hydrostatic_force, glm::vec3(0.0F));
    EXPECT_EQ(bad.drag_force, glm::vec3(0.0F));
}

TEST(HullForces, DragOpposesMotionAndNeverReversesIt) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.25F);
    w::HullScratch scratch;
    w::HullBody b = at(glm::vec3(0.0F, 0.0F, 0.0F));
    b.mass = 1000.0F;
    b.inverse_inertia = glm::mat3(1.0F / 300.0F);
    b.linear_velocity = glm::vec3(0.0F, -2.0F, 0.0F); // sinking: the bottom presses on the water
    const w::HullForces down = calm(box, b, 0.0F, scratch);
    EXPECT_GT(down.drag_force.y, 0.0F);
    // 0.5 rho C_D v^2 A on the 4 m^2 bottom, nothing from the sides but friction.
    EXPECT_NEAR(down.drag_force.y, 0.5F * k_rho * 1.0F * 4.0F * 4.0F, 0.02F * 8200.0F);
    b.linear_velocity = glm::vec3(3.0F, 0.0F, 0.0F);
    const w::HullForces along = calm(box, b, 0.0F, scratch);
    EXPECT_LT(along.drag_force.x, 0.0F);
    // Spinning about y: the drag torque opposes the spin.
    b.linear_velocity = glm::vec3(0.0F);
    b.angular_velocity = glm::vec3(0.0F, 2.0F, 0.0F);
    const w::HullForces spin = calm(box, b, 0.0F, scratch);
    EXPECT_LT(spin.drag_torque.y, 0.0F);
    // A light, fast body: one tick of drag at most stops it.
    b.mass = 0.5F;
    b.inverse_inertia = glm::mat3(10.0F);
    b.linear_velocity = glm::vec3(0.0F, -20.0F, 0.0F);
    b.angular_velocity = glm::vec3(0.0F, 30.0F, 0.0F);
    const w::HullForces light = calm(box, b, 0.0F, scratch);
    const glm::vec3 dv = light.drag_force * (1.0F / 120.0F) / b.mass;
    EXPECT_GE(glm::dot(b.linear_velocity + dv, b.linear_velocity), -1e-3F);
    const glm::vec3 dw = b.inverse_inertia * light.drag_torque * (1.0F / 120.0F);
    EXPECT_GE(glm::dot(b.angular_velocity + dw, b.angular_velocity), -1e-2F);
}

// R16.3: drag is through the water moving there, not still water.
TEST(HullForces, DragActsOnTheVelocityRelativeToTheWater) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.25F);
    w::HullScratch scratch;
    w::HullBody b = at(glm::vec3(0.0F, 0.2F, 0.0F));
    b.mass = 1000.0F;
    b.inverse_inertia = glm::mat3(1.0F / 300.0F);
    const glm::vec3 current(2.0F, 0.0F, -1.0F);
    const auto in_current = [&](const w::HullBody& body) {
        w::hull_offsets(box, body.rotation, scratch);
        for (std::size_t i = 0; i < box.vertices.size(); ++i) {
            scratch.depth[i] = -(body.position.y + scratch.offsets[i].y);
            scratch.water_velocity[i] = current;
        }
        return w::hull_forces(box, body, w::HullWater{}, {}, 1.0F / 120.0F, scratch);
    };
    // A still hull in moving water is pushed along with it.
    const w::HullForces still = in_current(b);
    EXPECT_GT(still.drag_force.x, 0.0F);
    EXPECT_LT(still.drag_force.z, 0.0F);
    EXPECT_EQ(still.water_velocity, current);
    // A hull moving with the water feels no drag at all.
    b.linear_velocity = current;
    const w::HullForces drifting = in_current(b);
    EXPECT_EQ(drifting.drag_force, glm::vec3(0.0F));
    // The same relative motion gives the same drag, whoever moves.
    b.linear_velocity = current + glm::vec3(0.0F, -1.0F, 0.0F);
    const w::HullForces sinking = in_current(b);
    w::HullBody calm_body = at(b.position);
    calm_body.mass = b.mass;
    calm_body.inverse_inertia = b.inverse_inertia;
    calm_body.linear_velocity = glm::vec3(0.0F, -1.0F, 0.0F);
    const w::HullForces still_water = calm(box, calm_body, 0.0F, scratch);
    EXPECT_NEAR(sinking.drag_force.y, still_water.drag_force.y, 1e-3F * std::abs(still_water.drag_force.y));
}

// R16.3: Kerner's slamming stops the hull's share of momentum when it hits
// the water hard, relaxed by the entry's intensity.
TEST(HullForces, SlammingStopsAHardWaterEntryOnly) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.5F); // S = 16 m^2
    // Every face dry at the last tick (states fresh from a build only record
    // their first tick; see SlamStateIsSeededAndFollowsEveryTick).
    const w::HullSlamState dry{glm::vec3(0.0F), true};
    std::vector<w::HullSlamState> slam(box.indices.size() / 3, dry);
    w::HullScratch scratch;
    w::HullBody b = at(glm::vec3(0.0F, 0.45F, 0.0F)); // bottom 5 cm under
    b.mass = 1000.0F;
    b.inverse_inertia = glm::mat3(1.0F / 300.0F);
    b.linear_velocity = glm::vec3(0.0F, -3.0F, 0.0F);
    const float dt = 1.0F / 120.0F;
    const auto entry = [&] {
        w::hull_offsets(box, b.rotation, scratch);
        for (std::size_t i = 0; i < box.vertices.size(); ++i) {
            scratch.depth[i] = -(b.position.y + scratch.offsets[i].y);
        }
        return w::hull_forces(box, b, w::HullWater{}, {}, dt, scratch, slam);
    };
    // First contact: the 4 m^2 bottom sweeps 12 m^3/s out of nothing, an
    // intensity of 3 m/s / dt = 360 m/s^2 > 100: the full stopping force of
    // its share 2 A / S = 0.5 of the hull, m v 0.5 / dt = 180 kN, upward.
    const w::HullForces first = entry();
    EXPECT_NEAR(first.slamming_force.y, 1000.0F * 3.0F * 0.5F / dt, 0.005F * 180000.0F);
    EXPECT_NEAR(first.slamming_force.x, 0.0F, 1.0F);
    EXPECT_NEAR(first.slamming_force.z, 0.0F, 1.0F);
    // The same entry a tick later: no change in the swept water, no slam.
    const w::HullForces steady = entry();
    EXPECT_LT(glm::length(steady.slamming_force), 1.0F);
    // Rising out of the water: no slam.
    std::fill(slam.begin(), slam.end(), dry);
    b.linear_velocity = glm::vec3(0.0F, 3.0F, 0.0F);
    EXPECT_EQ(entry().slamming_force, glm::vec3(0.0F));
    // A gentle entry is barely felt: intensity 0.3 / dt = 36 m/s^2 of 100,
    // so (0.36)^2 of the stop.
    std::fill(slam.begin(), slam.end(), dry);
    b.linear_velocity = glm::vec3(0.0F, -0.3F, 0.0F);
    const float gentle_stop = 1000.0F * 0.3F * 0.5F / dt;
    EXPECT_NEAR(entry().slamming_force.y, 0.36F * 0.36F * gentle_stop, 0.01F * gentle_stop);
    // Without slam states there is no slamming.
    b.linear_velocity = glm::vec3(0.0F, -3.0F, 0.0F);
    w::hull_offsets(box, b.rotation, scratch);
    for (std::size_t i = 0; i < box.vertices.size(); ++i) scratch.depth[i] = -(b.position.y + scratch.offsets[i].y);
    EXPECT_EQ(w::hull_forces(box, b, w::HullWater{}, {}, dt, scratch).slamming_force, glm::vec3(0.0F));
    // A light hull: the slam (with the drag) at most stops it in one tick.
    std::fill(slam.begin(), slam.end(), dry);
    b.mass = 5.0F;
    const w::HullForces light = entry();
    const glm::vec3 v_after = b.linear_velocity + light.drag_force * (dt / b.mass);
    EXPECT_GE(glm::dot(v_after, b.linear_velocity), -1e-3F);
}

TEST(HullForces, IttcFrictionLine) {
    EXPECT_NEAR(w::ittc_friction(1.0e7F), 0.075F / 25.0F, 1e-7F);
    EXPECT_NEAR(w::ittc_friction(1.0e9F), 0.075F / 49.0F, 1e-7F);
    EXPECT_EQ(w::ittc_friction(0.0F), w::ittc_friction(1.0e4F)); // clamped below the line's range
    EXPECT_EQ(w::ittc_friction(std::nanf("")), w::ittc_friction(1.0e4F));
}

TEST(HullForces, SameInputsSameBits) {
    const w::HullMesh hull = w::hull_capsule(1.5F, 0.6F, 0.2F);
    w::HullBody b = at(glm::vec3(2.0F, -0.1F, 5.0F), glm::angleAxis(0.3F, glm::vec3(0.0F, 0.0F, 1.0F)));
    b.mass = 900.0F;
    b.inverse_inertia = glm::mat3(1.0F / 400.0F);
    b.linear_velocity = glm::vec3(1.0F, -0.5F, 0.25F);
    b.angular_velocity = glm::vec3(0.1F, 0.4F, -0.2F);
    const auto run = [&] {
        w::HullScratch scratch;
        w::hull_offsets(hull, b.rotation, scratch);
        for (std::size_t i = 0; i < hull.vertices.size(); ++i) {
            const glm::vec3 p = b.position + scratch.offsets[i];
            scratch.depth[i] = 0.3F * std::sin(0.7F * p.x) * std::cos(0.4F * p.z) - p.y;
        }
        return w::hull_forces(hull, b, w::HullWater{}, {}, 1.0F / 120.0F, scratch);
    };
    const w::HullForces a = run();
    const w::HullForces c = run();
    EXPECT_EQ(a.hydrostatic_force, c.hydrostatic_force);
    EXPECT_EQ(a.hydrostatic_torque, c.hydrostatic_torque);
    EXPECT_EQ(a.drag_force, c.drag_force);
    EXPECT_EQ(a.drag_torque, c.drag_torque);
    EXPECT_GT(a.submerged_volume, 0.0F);
}
