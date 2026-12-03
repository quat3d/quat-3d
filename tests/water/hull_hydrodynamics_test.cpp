// Wave-relative hydrodynamics on a hull (ROADMAP R16.3), the details a
// coarser test would let regress: the drag limiter and the Reynolds number
// use the motion through the water, the waterline cut interpolates the
// water's velocity, the reported water velocity averages the wetted
// vertices only, the slam scales with cos(theta) and turns the hull about
// where it hits, and slam states are seeded on a hull's first tick and
// follow every tick (with slamming on or off).

#include <cmath>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/water/hull_buoyancy.hpp"

namespace {

namespace w = engine::water;

constexpr float k_dt = 1.0F / 120.0F;

// A flat surface at world y = 0; the water moves with `water(local offset)`.
template <typename Water>
w::HullForces in_water(const w::HullMesh& mesh, const w::HullBody& b, const w::HullCoefficients& k,
                       w::HullScratch& scratch, Water water, std::vector<w::HullSlamState>* slam = nullptr) {
    w::hull_offsets(mesh, b.rotation, scratch);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        scratch.depth[i] = -(b.position.y + scratch.offsets[i].y);
        scratch.water_velocity[i] = water(scratch.offsets[i], scratch.depth[i]);
    }
    if (slam != nullptr) return w::hull_forces(mesh, b, w::HullWater{}, k, k_dt, scratch, *slam);
    return w::hull_forces(mesh, b, w::HullWater{}, k, k_dt, scratch);
}

w::HullBody body_at(glm::vec3 p, float mass) {
    w::HullBody b;
    b.position = p;
    b.mass = mass;
    b.inverse_inertia = glm::mat3(mass > 0.0F ? 1.0F / (0.3F * mass) : 0.0F);
    return b;
}

w::HullCoefficients only_slamming() {
    w::HullCoefficients k;
    k.pressure_drag = 0.0F;
    k.suction_drag = 0.0F;
    k.skin_friction = 0.0F;
    return k;
}

} // namespace

TEST(HullHydrodynamics, TheLimiterStopsTheMotionThroughTheWaterNotTheMotion) {
    // A light still hull in a 3 m/s current: the drag may bring it up to
    // the current within the tick, never past it.
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.25F);
    w::HullScratch scratch;
    const w::HullBody b = body_at(glm::vec3(0.0F, 0.2F, 0.0F), 2.0F);
    const glm::vec3 current(3.0F, 0.0F, 0.0F);
    const w::HullForces f = in_water(box, b, {}, scratch, [&](glm::vec3, float) { return current; });
    const glm::vec3 v_after = b.linear_velocity + f.drag_force * (k_dt / b.mass);
    EXPECT_NEAR(v_after.x, 3.0F, 0.01F);
    EXPECT_LE(v_after.x, 3.0F + 1e-3F);
}

TEST(HullHydrodynamics, TheReynoldsNumberUsesTheMotionThroughTheWater) {
    // Skin friction alone (its ITTC coefficient depends on the Reynolds
    // number): a still hull in a 1 m/s current feels what a hull moving at
    // 1 m/s through still water does.
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.25F);
    w::HullScratch scratch;
    w::HullCoefficients k;
    k.pressure_drag = 0.0F;
    k.suction_drag = 0.0F;
    w::HullBody still = body_at(glm::vec3(0.0F, 0.2F, 0.0F), 0.0F);
    const w::HullForces in_current =
        in_water(box, still, k, scratch, [](glm::vec3, float) { return glm::vec3(1.0F, 0.0F, 0.0F); });
    w::HullBody moving = still;
    moving.linear_velocity = glm::vec3(-1.0F, 0.0F, 0.0F);
    const w::HullForces through_still =
        in_water(box, moving, k, scratch, [](glm::vec3, float) { return glm::vec3(0.0F); });
    ASSERT_GT(in_current.drag_force.x, 1.0F);
    EXPECT_NEAR(in_current.drag_force.x, through_still.drag_force.x, 1e-5F * through_still.drag_force.x);
}

TEST(HullHydrodynamics, TheWaterlineCutInterpolatesTheWaterVelocity) {
    // One triangle, its tip under water: the cut points sit halfway up its
    // edges, where the water (0 at the tip, -3 m/s in z at the dry corners)
    // moves at -1.5 m/s. The submerged triangle's centroid then sees -1 m/s,
    // pressing its +z face into the water at 1 m/s.
    w::HullMesh tri;
    tri.vertices = {glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(1.0F, 1.0F, 0.0F), glm::vec3(-1.0F, 1.0F, 0.0F)};
    tri.indices = {0, 1, 2};
    tri.area = 2.0F;
    tri.length = 2.0F;
    w::HullScratch scratch;
    const w::HullBody b = body_at(glm::vec3(0.0F), 0.0F);
    const w::HullForces f = in_water(tri, b, {}, scratch, [](glm::vec3, float depth) {
        return depth > 0.0F ? glm::vec3(0.0F) : glm::vec3(0.0F, 0.0F, -3.0F);
    });
    // 0.5 rho C_p v^2 A, A = 0.5 m^2 under water, against +z.
    EXPECT_NEAR(f.drag_force.z, -0.5F * 1025.0F * 1.0F * 0.5F, 0.5F);
    EXPECT_NEAR(f.drag_force.x, 0.0F, 1e-3F);
    EXPECT_NEAR(f.drag_force.y, 0.0F, 1e-3F);
}

TEST(HullHydrodynamics, TheWaterVelocityAveragesTheWettedVerticesOnly) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.25F);
    w::HullScratch scratch;
    const w::HullBody b = body_at(glm::vec3(0.0F, 0.2F, 0.0F), 1000.0F);
    // The field above the surface (where nothing is wet) must not count.
    const w::HullForces f = in_water(box, b, {}, scratch, [](glm::vec3, float depth) {
        return depth > 0.0F ? glm::vec3(3.0F, 0.0F, -1.0F) : glm::vec3(-5.0F, 2.0F, 7.0F);
    });
    EXPECT_NEAR(f.water_velocity.x, 3.0F, 1e-5F);
    EXPECT_NEAR(f.water_velocity.y, 0.0F, 1e-5F);
    EXPECT_NEAR(f.water_velocity.z, -1.0F, 1e-5F);
}

TEST(HullHydrodynamics, AnObliqueSlamScalesWithCosThetaAndTurnsTheHull) {
    // The box's bottom (4 m^2) and the 5 cm strip of its +x side (0.1 m^2)
    // hit the water at 45 degrees, v = (3, -3, 0); slam_accel_max is tiny,
    // so each face gets its full stopping force times cos(theta):
    // F = -m (2 A / S) cos(theta) v / dt, summed.
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.5F); // S = 16 m^2
    w::HullScratch scratch;
    w::HullBody b = body_at(glm::vec3(0.0F, 0.45F, 0.0F), 1000.0F);
    b.linear_velocity = glm::vec3(3.0F, -3.0F, 0.0F);
    w::HullCoefficients k = only_slamming();
    k.slam_accel_max = 1e-3F;
    std::vector<w::HullSlamState> slam(box.indices.size() / 3, w::HullSlamState{glm::vec3(0.0F), true});
    const w::HullForces f =
        in_water(box, b, k, scratch, [](glm::vec3, float) { return glm::vec3(0.0F); }, &slam);
    const float cos_theta = std::sqrt(0.5F);
    const float per_area = b.mass * 2.0F / (box.area * k_dt) * cos_theta; // N per (m^2 m/s)
    const glm::vec3 want = -per_area * (4.0F + 0.1F) * b.linear_velocity;
    EXPECT_NEAR(f.slamming_force.x, want.x, 0.005F * std::abs(want.x));
    EXPECT_NEAR(f.slamming_force.y, want.y, 0.005F * std::abs(want.y));
    EXPECT_NEAR(f.slamming_force.z, 0.0F, 1.0F);
    // Each face's slam acts at its submerged centroid: the bottom's at
    // (0, -0.5, 0), the strip's at (1, -0.475, 0), so about z:
    // -per_area * (sum A c) x v.
    const glm::vec3 moment = 4.0F * glm::vec3(0.0F, -0.5F, 0.0F) + 0.1F * glm::vec3(1.0F, -0.475F, 0.0F);
    const glm::vec3 want_torque = -per_area * glm::cross(moment, b.linear_velocity);
    EXPECT_NEAR(f.drag_torque.z, want_torque.z, 0.01F * std::abs(want_torque.z));
    EXPECT_NEAR(f.drag_torque.x, 0.0F, 10.0F);
    EXPECT_NEAR(f.drag_torque.y, 0.0F, 10.0F);
}

TEST(HullHydrodynamics, SlamStateIsSeededAndFollowsEveryTick) {
    const w::HullMesh box = w::hull_box(glm::vec3(1.0F, 0.5F, 1.0F), 0.5F);
    w::HullScratch scratch;
    w::HullBody b = body_at(glm::vec3(0.0F, 0.2F, 0.0F), 1000.0F);
    const auto still_water = [](glm::vec3, float) { return glm::vec3(0.0F); };
    const auto orbital = [](glm::vec3, float) { return glm::vec3(1.5F, -0.5F, 0.0F); };
    // A hull built afloat in moving water (fresh states): its first tick
    // only records what each face sweeps, so it does not slam, nor after.
    std::vector<w::HullSlamState> slam(box.indices.size() / 3);
    EXPECT_EQ(in_water(box, b, {}, scratch, orbital, &slam).slamming_force, glm::vec3(0.0F));
    EXPECT_LT(glm::length(in_water(box, b, {}, scratch, orbital, &slam).slamming_force), 1.0F);
    // A real entry after that still slams.
    b.linear_velocity = glm::vec3(0.0F, -3.0F, 0.0F);
    EXPECT_GT(in_water(box, b, {}, scratch, still_water, &slam).slamming_force.y, 1000.0F);
    // With slamming off the states still follow the hull: turning it back
    // on compares against the last tick, not one from before.
    w::HullCoefficients off;
    off.slamming = 0.0F;
    b.linear_velocity = glm::vec3(0.0F, -1.0F, 0.0F);
    for (int tick = 0; tick < 3; ++tick) {
        EXPECT_EQ(in_water(box, b, off, scratch, still_water, &slam).slamming_force, glm::vec3(0.0F));
    }
    EXPECT_LT(glm::length(in_water(box, b, {}, scratch, still_water, &slam).slamming_force), 1.0F);
}
