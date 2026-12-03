#pragma once

// Hull buoyancy on a wavy surface (ROADMAP R16.2, R16.3): the hydrostatic
// and hydrodynamic forces on a rigid hull, integrated over its triangles.
//
// The method is Kerner's (J. Kerner, "Water interaction model for boats in
// video games", Gamasutra 2015, parts 1 and 2):
//
//  1. The hull is a closed triangle mesh in body space. Each tick the
//     caller samples the water surface above every vertex (the FFT ocean's
//     deterministic CPU reference) and passes each vertex's depth below it.
//  2. Every triangle is clipped against the waterline: the depth is linear
//     over a triangle, so its submerged part is the polygon where depth > 0,
//     cut where an edge crosses depth 0 (at most a quad, split in two).
//  3. Hydrostatic pressure p = rho g depth acts on each submerged triangle
//     along its inward normal. Depth is linear over the triangle, so the
//     force and its moment have closed forms (exact, not a centroid
//     estimate): with area vector a = A n and vertex depths d_i,
//       F = -rho g (d0 + d1 + d2) / 3 a,
//       M = -rho g / 12 (sum d_i q_i + (sum d_i)(sum q_i)) x a
//     (q_i relative to the centre of mass; from the integrals of products
//     of barycentric coordinates, A (1 + delta_ij) / 12). On a flat surface
//     the waterline cut carries zero pressure, so for any closed hull the
//     sum is exactly Archimedes' force through the centre of buoyancy; on
//     waves it is the Froude-Krylov hydrostatic force of the local surface.
//  4. Hydrodynamic forces per submerged triangle, from the velocity of its
//     centroid through still water (Kerner part 2):
//     - pressure drag on faces moving into the water and suction on faces
//       moving away, 0.5 rho C v^2 A |cos theta|^f along the normal (Kerner's
//       quadratic term, with the fall-off exponent f = 0.5; his linear term
//       is left to the body's implicit linear drag, and his slamming force
//       to R16.3);
//     - viscous skin friction along the face, 0.5 rho C_F |v|^2 A along the
//       tangential flow (Kerner's v_f = |v| u_t), with
//       C_F from the ITTC 1957 model-ship correlation line,
//       C_F = 0.075 / (log10 Rn - 2)^2, Rn = V L / nu.
//     Every velocity is relative to the water moving there (R16.3): the
//     caller gives each vertex the waves' orbital velocity.
//  5. Slamming (R16.3; Kerner part 2): "the force required to completely
//     stop the motion of the vehicle in one frame", relaxed by the
//     intensity of the collision. Per original triangle moving into the
//     water (cos theta > 0 between its normal and its submerged part's
//     relative velocity v): the intensity is the rate of change of the
//     water it sweeps per second, Gamma = |A_sub v - (A_sub v)_prev| /
//     (A dt), and F = -clamp(Gamma / slam_accel_max, 0, 1)^2 cos(theta)
//     m v (2 A_sub / S) / dt, the stopping force of the triangle's share of
//     the hull (2 A_sub / S, as E. Nordeus's "Make a realistic boat in
//     Unity" implementation of the model shares it) with a quadratic transition. It needs last tick's A_sub v
//     per triangle (HullSlamState).
//     An explicit quadratic drag can overshoot on a light body in one tick,
//     so the summed drag (slamming included) is scaled down, if needed, to
//     never more than stop the body's motion through the water (its velocity
//     relative to the mean water velocity of its wetted vertices) or its
//     spin within the tick.
//
// Everything here is plain float arithmetic in a fixed order, compiled
// without contraction (engine_water), with det_math for the one logarithm:
// the same inputs give the same bits on every platform.

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace engine::water {

// Upper bound on a generated hull's triangles; finer requests coarsen.
inline constexpr std::uint32_t k_max_hull_triangles = 8192;

// A closed hull in body space (centre of mass at the origin), triangles
// counter-clockwise seen from outside.
struct HullMesh {
    std::vector<glm::vec3>     vertices;
    std::vector<std::uint32_t> indices; // three per triangle
    float volume = 0.0F; // enclosed, m^3
    float area = 0.0F;   // surface, m^2
    float length = 0.0F; // largest extent, m (the Reynolds number's length)
    float radius = 0.0F; // farthest vertex from the origin, m
};

// Recomputes volume, area, length and radius; flips the winding when the
// enclosed volume came out negative.
void measure_hull(HullMesh& mesh);

// Generated hulls, subdivided so no edge is much longer than `max_edge_m`
// (each surface vertex samples the waves). Spheres and capsules are scaled
// to enclose exactly the analytic volume, so a fully submerged hull
// displaces what the collider does.
[[nodiscard]] HullMesh hull_box(glm::vec3 half_extents, float max_edge_m);
[[nodiscard]] HullMesh hull_sphere(float radius, float max_edge_m);
// Along Y: `half_height` is half the cylinder's length (as Jolt's capsule).
[[nodiscard]] HullMesh hull_capsule(float half_height, float radius, float max_edge_m);

// The rigid body this tick.
struct HullBody {
    glm::vec3 position{0.0F}; // centre of mass, world
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    glm::vec3 linear_velocity{0.0F};
    glm::vec3 angular_velocity{0.0F};
    float     mass = 0.0F;                 // kg (0: no drag limit)
    glm::mat3 inverse_inertia{0.0F};       // world space, 1/(kg m^2)
};

struct HullWater {
    float density = 1025.0F;                // kg/m^3
    float gravity = 9.81F;                  // m/s^2, downward
    float kinematic_viscosity = 1.19e-6F;   // m^2/s (sea water, 15 C)
};

struct HullCoefficients {
    float pressure_scale = 1.0F; // multiplier on the hydrostatic pressure
    float pressure_drag = 1.0F;  // C of faces moving into the water
    float suction_drag = 0.5F;   // C of faces moving away from it
    float skin_friction = 1.0F;  // multiplier on the ITTC 1957 friction
    float slamming = 1.0F;       // multiplier on the slamming force (R16.3)
    float slam_accel_max = 100.0F; // m/s^2: intensity of a full stop
};

// One triangle's water entry at the last tick (R16.3): A_sub v, the water
// its submerged part swept per second (zero for a dry triangle). A state
// that has not seen a tick yet (a hull just built, e.g. spawned afloat in
// moving water) only records its first tick: the slam compares against
// what the face swept before, not against nothing.
struct HullSlamState {
    glm::vec3 swept{0.0F};
    bool      primed = false; // swept holds a previous tick
};

struct HullForces {
    glm::vec3 hydrostatic_force{0.0F};
    glm::vec3 hydrostatic_torque{0.0F}; // about the centre of mass
    glm::vec3 drag_force{0.0F};  // slamming included
    glm::vec3 drag_torque{0.0F};
    glm::vec3 slamming_force{0.0F}; // the slamming part of drag_force (R16.3)
    glm::vec3 water_velocity{0.0F}; // mean over the wetted vertices (R16.3)
    float     submerged_volume = 0.0F;  // m^3, below the waterline
    float     submerged_fraction = 0.0F; // of the hull's volume, 0..1
    float     wetted_area = 0.0F;        // m^2
    glm::vec3 centre_of_buoyancy{0.0F}; // world; the centre of mass when dry
    bool      valid = true;              // false: non-finite input, no forces
};

// Reused buffers of hull_forces (no allocation once warm).
struct HullScratch {
    std::vector<glm::vec3> offsets;   // rotated vertices (world minus position)
    std::vector<float>     depth;     // per vertex, positive below the surface
    std::vector<glm::vec3> water_velocity; // per vertex, m/s (R16.3; zeros: still water)
    std::vector<glm::vec3> waterline; // cut segments, two points each
};

// World offsets of the vertices (rotation applied): vertex i sits at
// body.position + scratch.offsets[i]. The caller then fills scratch.depth
// with the surface height above each vertex minus its height, and (for
// wave-relative drag) scratch.water_velocity, which this resets to zero.
void hull_offsets(const HullMesh& mesh, const glm::quat& rotation, HullScratch& scratch);

// The forces on `mesh` for the depths in `scratch`, for a tick of `dt`.
// With `slam` (one state per triangle, carried from tick to tick) it adds
// the slamming force and updates the states, also while
// coefficients.slamming is 0 (so turning it on compares against the last
// tick); without, no slamming.
[[nodiscard]] HullForces hull_forces(const HullMesh& mesh, const HullBody& body,
                                     const HullWater& water, const HullCoefficients& coefficients,
                                     float dt, HullScratch& scratch);
[[nodiscard]] HullForces hull_forces(const HullMesh& mesh, const HullBody& body,
                                     const HullWater& water, const HullCoefficients& coefficients,
                                     float dt, HullScratch& scratch, std::span<HullSlamState> slam);

// The ITTC 1957 friction coefficient for Reynolds number `rn` (clamped to
// at least 1e4, below which the line does not apply).
[[nodiscard]] float ittc_friction(float rn);

} // namespace engine::water
