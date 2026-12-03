// Hull buoyancy forces (ROADMAP R16.2; wave-relative drag and slamming
// R16.3; Kerner 2015). See include/engine/water/hull_buoyancy.hpp for the
// method.

#include "engine/water/hull_buoyancy.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "geometry/det_math.hpp"

namespace engine::water {

namespace {

struct WetVertex {
    glm::vec3 q{0.0F}; // offset from the centre of mass
    float     depth = 0.0F;
    glm::vec3 u{0.0F}; // the water's velocity there (R16.3)
};

bool finite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Accumulated over the submerged triangles.
struct Sums {
    glm::vec3 force{0.0F};
    glm::vec3 torque{0.0F};
    glm::vec3 drag_force{0.0F};
    glm::vec3 drag_torque{0.0F};
    float     volume = 0.0F;
    glm::vec3 volume_moment{0.0F}; // sum of tetrahedron volume x centroid
    float     wetted_area = 0.0F;
    glm::vec3 slam_force{0.0F}; // part of drag_force (R16.3)
};

// One original triangle's submerged part, gathered from its pieces for the
// slamming force: area, area-weighted relative velocity and centroid.
struct Swept {
    float     area = 0.0F;
    glm::vec3 area_velocity{0.0F}; // sum of piece area x relative velocity
    glm::vec3 area_centroid{0.0F}; // sum of piece area x centroid
};

struct TriangleTerms {
    float     pressure = 0.0F;    // rho g, times the pressure scale
    float     half_rho = 0.0F;    // 0.5 rho
    float     pressure_drag = 0.0F;
    float     suction_drag = 0.0F;
    float     friction = 0.0F;    // C_F
    glm::vec3 linear_velocity{0.0F};
    glm::vec3 angular_velocity{0.0F};
};

// One submerged triangle (depths >= 0, counter-clockwise from outside).
void integrate(const WetVertex& v0, const WetVertex& v1, const WetVertex& v2, const TriangleTerms& t,
               Sums& s, Swept& swept) {
    const glm::vec3 a = 0.5F * glm::cross(v1.q - v0.q, v2.q - v0.q); // area vector
    const float area = glm::length(a);
    if (!(area > 0.0F)) return;
    // Hydrostatic pressure, linear in depth over the triangle: exact.
    const float depth_sum = v0.depth + v1.depth + v2.depth;
    s.force -= (t.pressure * depth_sum / 3.0F) * a;
    const glm::vec3 first = v0.depth * v0.q + v1.depth * v1.q + v2.depth * v2.q +
                            depth_sum * (v0.q + v1.q + v2.q);
    s.torque -= (t.pressure / 12.0F) * glm::cross(first, a);
    // The submerged volume, as tetrahedra from the centre of mass.
    const float vol = glm::dot(v0.q, glm::cross(v1.q, v2.q)) / 6.0F;
    s.volume += vol;
    s.volume_moment += (vol * 0.25F) * (v0.q + v1.q + v2.q);
    s.wetted_area += area;
    // Hydrodynamics at the centroid (Kerner 2015, part 2), through the
    // water moving there (the waves' orbital velocity, R16.3).
    const glm::vec3 c = (v0.q + v1.q + v2.q) / 3.0F;
    const glm::vec3 u = (v0.u + v1.u + v2.u) / 3.0F;
    const glm::vec3 v = t.linear_velocity + glm::cross(t.angular_velocity, c) - u;
    swept.area += area;
    swept.area_velocity += area * v;
    swept.area_centroid += area * c;
    const float speed2 = glm::dot(v, v);
    if (!(speed2 > 1e-12F)) return;
    const float speed = std::sqrt(speed2);
    const glm::vec3 n = a / area;
    const float vn = glm::dot(v, n);
    const float cos_theta = vn / speed;
    glm::vec3 f(0.0F);
    if (cos_theta > 0.0F) { // pressing into the water
        f -= (t.half_rho * t.pressure_drag * speed2 * area * std::sqrt(cos_theta)) * n;
    } else if (cos_theta < 0.0F) { // drawing away from it: suction
        f += (t.half_rho * t.suction_drag * speed2 * area * std::sqrt(-cos_theta)) * n;
    }
    // Skin friction: Kerner turns the whole flow speed along the face,
    // v_f = |v| u_t (u_t the tangential direction), F = 0.5 rho C_F A |v_f| v_f.
    const glm::vec3 vt = v - vn * n;
    const float vt_len = glm::length(vt);
    if (vt_len > 1e-6F * speed) f -= (t.half_rho * t.friction * area * speed2 / vt_len) * vt;
    s.drag_force += f;
    s.drag_torque += glm::cross(c, f);
}

// The submerged part of triangle (a, b, c): at most four vertices. A cut
// point is interpolated from the submerged end of its edge, so the two
// triangles sharing an edge cut it at the same bits (a closed waterline).
int clip(const WetVertex (&tri)[3], WetVertex (&out)[4], glm::vec3& entry, glm::vec3& exit) {
    int n = 0;
    for (int k = 0; k < 3; ++k) {
        const WetVertex& cur = tri[k];
        const WetVertex& nxt = tri[(k + 1) % 3];
        const bool cur_wet = cur.depth > 0.0F;
        if (cur_wet) out[n++] = cur;
        if (cur_wet != (nxt.depth > 0.0F)) {
            const WetVertex& wet = cur_wet ? cur : nxt;
            const WetVertex& dry = cur_wet ? nxt : cur;
            const float s = wet.depth / (wet.depth - dry.depth);
            const glm::vec3 p = wet.q + (dry.q - wet.q) * s;
            out[n++] = WetVertex{p, 0.0F, wet.u + (dry.u - wet.u) * s};
            (cur_wet ? exit : entry) = p;
        }
    }
    return n;
}

} // namespace

float ittc_friction(float rn) {
    const double r = std::isfinite(rn) ? std::max(static_cast<double>(rn), 1.0e4) : 1.0e4;
    constexpr double ln10 = 2.30258509299404590109;
    const double l = geometry::det::log(r) / ln10 - 2.0;
    return static_cast<float>(0.075 / (l * l));
}

void hull_offsets(const HullMesh& mesh, const glm::quat& rotation, HullScratch& scratch) {
    const glm::mat3 r = glm::mat3_cast(rotation);
    scratch.offsets.resize(mesh.vertices.size());
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) scratch.offsets[i] = r * mesh.vertices[i];
    scratch.depth.assign(mesh.vertices.size(), 0.0F);
    scratch.water_velocity.assign(mesh.vertices.size(), glm::vec3(0.0F));
}

HullForces hull_forces(const HullMesh& mesh, const HullBody& body, const HullWater& water,
                       const HullCoefficients& k, float dt, HullScratch& scratch) {
    return hull_forces(mesh, body, water, k, dt, scratch, {});
}

HullForces hull_forces(const HullMesh& mesh, const HullBody& body, const HullWater& water,
                       const HullCoefficients& k, float dt, HullScratch& scratch,
                       std::span<HullSlamState> slam) {
    HullForces out;
    out.centre_of_buoyancy = body.position;
    if (scratch.offsets.size() != mesh.vertices.size() || scratch.depth.size() != mesh.vertices.size() ||
        !finite(body.position) || !finite(body.linear_velocity) || !finite(body.angular_velocity)) {
        out.valid = false;
        return out;
    }
    const bool moving_water = scratch.water_velocity.size() == mesh.vertices.size();
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        if (!finite(scratch.offsets[i]) || !std::isfinite(scratch.depth[i]) ||
            (moving_water && !finite(scratch.water_velocity[i]))) {
            out.valid = false;
            return out;
        }
    }
    const auto water_at = [&](std::uint32_t i) {
        return moving_water ? scratch.water_velocity[i] : glm::vec3(0.0F);
    };
    // The water the hull moves through, on average over its wetted
    // vertices: the reference for the Reynolds number and the drag limiter.
    glm::vec3 mean_water(0.0F);
    if (moving_water) {
        int wetted = 0;
        for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
            if (scratch.depth[i] > 0.0F) {
                mean_water += scratch.water_velocity[i];
                ++wetted;
            }
        }
        if (wetted > 0) mean_water /= static_cast<float>(wetted);
    }
    const glm::vec3 relative = body.linear_velocity - mean_water;
    TriangleTerms t;
    t.pressure = std::max(water.density, 0.0F) * std::max(water.gravity, 0.0F) * std::max(k.pressure_scale, 0.0F);
    t.half_rho = 0.5F * std::max(water.density, 0.0F);
    t.pressure_drag = std::max(k.pressure_drag, 0.0F);
    t.suction_drag = std::max(k.suction_drag, 0.0F);
    const float nu = std::max(water.kinematic_viscosity, 1e-9F);
    t.friction = std::max(k.skin_friction, 0.0F) * ittc_friction(glm::length(relative) * mesh.length / nu);
    t.linear_velocity = body.linear_velocity;
    t.angular_velocity = body.angular_velocity;

    // Slamming (R16.3): Kerner's water-entry force, which relaxes a
    // perfectly stiff response by the collision's intensity.
    // The states follow every tick they are given, slamming or not.
    const std::size_t triangles = mesh.indices.size() / 3;
    const bool tracking = slam.size() == triangles;
    const bool slamming = tracking && k.slamming > 0.0F && body.mass > 0.0F && dt > 0.0F && mesh.area > 0.0F &&
                          k.slam_accel_max > 0.0F;

    Sums s;
    scratch.waterline.clear();
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const std::uint32_t i0 = mesh.indices[i];
        const std::uint32_t i1 = mesh.indices[i + 1];
        const std::uint32_t i2 = mesh.indices[i + 2];
        const WetVertex tri[3] = {{scratch.offsets[i0], scratch.depth[i0], water_at(i0)},
                                  {scratch.offsets[i1], scratch.depth[i1], water_at(i1)},
                                  {scratch.offsets[i2], scratch.depth[i2], water_at(i2)}};
        const int wet = (tri[0].depth > 0.0F ? 1 : 0) + (tri[1].depth > 0.0F ? 1 : 0) + (tri[2].depth > 0.0F ? 1 : 0);
        Swept swept;
        if (wet == 3) {
            integrate(tri[0], tri[1], tri[2], t, s, swept);
        } else if (wet > 0) {
            WetVertex poly[4];
            glm::vec3 entry(0.0F);
            glm::vec3 exit(0.0F);
            const int n = clip(tri, poly, entry, exit);
            integrate(poly[0], poly[1], poly[2], t, s, swept);
            if (n == 4) integrate(poly[0], poly[2], poly[3], t, s, swept);
            // The wet polygon runs exit -> entry along the cut; the lid
            // closing the submerged volume runs it the other way.
            scratch.waterline.push_back(entry);
            scratch.waterline.push_back(exit);
        }
        if (!tracking) continue;
        HullSlamState& state = slam[i / 3];
        const glm::vec3 previous = state.swept;
        const bool primed = state.primed;
        state.swept = swept.area_velocity; // A_sub v: water swept per second
        state.primed = true;
        if (!slamming || !primed || !(swept.area > 0.0F)) continue;
        const glm::vec3 a = 0.5F * glm::cross(tri[1].q - tri[0].q, tri[2].q - tri[0].q);
        const float tri_area = glm::length(a);
        if (!(tri_area > 0.0F)) continue;
        const glm::vec3 v = swept.area_velocity / swept.area; // mean relative velocity
        const float speed = glm::length(v);
        if (!(speed > 1e-6F)) continue;
        const float cos_theta = glm::dot(v, a) / (speed * tri_area);
        if (!(cos_theta > 0.0F)) continue; // only faces entering the water
        // The collision's intensity: how fast the swept volume changes, per
        // area of the triangle (an acceleration), against slam_accel_max.
        const float gamma = glm::length(swept.area_velocity - previous) / (tri_area * dt);
        const float ramp = std::min(gamma / k.slam_accel_max, 1.0F);
        // The force that stops this triangle's share (2 A / S) of the hull's
        // momentum within the step, relaxed by ramp^2 and cos(theta).
        const glm::vec3 stop = (body.mass * 2.0F * swept.area / (mesh.area * dt)) * v;
        const glm::vec3 f = -(k.slamming * ramp * ramp * cos_theta) * stop;
        s.slam_force += f;
        s.drag_force += f;
        s.drag_torque += glm::cross(swept.area_centroid / swept.area, f);
    }
    // Close the submerged volume with a fan from the waterline's centroid
    // (flat on calm water, where it is exact).
    if (!scratch.waterline.empty()) {
        glm::vec3 o(0.0F);
        for (const glm::vec3& p : scratch.waterline) o += p;
        o /= static_cast<float>(scratch.waterline.size());
        for (std::size_t i = 0; i + 1 < scratch.waterline.size(); i += 2) {
            const glm::vec3& a = scratch.waterline[i];
            const glm::vec3& b = scratch.waterline[i + 1];
            const float vol = glm::dot(o, glm::cross(a, b)) / 6.0F;
            s.volume += vol;
            s.volume_moment += (vol * 0.25F) * (o + a + b);
        }
    }
    // Drag (slamming included) never more than stops the motion through the
    // water within the tick: scale it down where an explicit step would
    // reverse the velocity relative to the water, or the spin.
    float scale = 1.0F;
    if (body.mass > 0.0F && dt > 0.0F) {
        const glm::vec3 dv = s.drag_force * (dt / body.mass);
        const float vv = glm::dot(relative, relative);
        const float along = glm::dot(dv, relative);
        if (along < -vv) scale = std::min(scale, vv / -along);
        const glm::vec3 dw = body.inverse_inertia * s.drag_torque * dt;
        const float ww = glm::dot(body.angular_velocity, body.angular_velocity);
        const float spin = glm::dot(dw, body.angular_velocity);
        if (spin < -ww) scale = std::min(scale, ww / -spin);
    }
    out.hydrostatic_force = s.force;
    out.hydrostatic_torque = s.torque;
    out.drag_force = s.drag_force * scale;
    out.drag_torque = s.drag_torque * scale;
    out.slamming_force = s.slam_force * scale;
    out.water_velocity = mean_water;
    out.submerged_volume = std::max(s.volume, 0.0F);
    out.submerged_fraction = mesh.volume > 0.0F ? std::clamp(out.submerged_volume / mesh.volume, 0.0F, 1.0F) : 0.0F;
    out.wetted_area = s.wetted_area;
    if (s.volume > 1e-9F) out.centre_of_buoyancy = body.position + s.volume_moment / s.volume;
    return out;
}

} // namespace engine::water
