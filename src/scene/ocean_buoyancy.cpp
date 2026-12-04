// Hull buoyancy on the ocean (ROADMAP R16.2): each Buoyancy body's hull
// mesh, the wave height under every vertex from the CPU reference, Kerner's
// per-triangle forces (engine/water/hull_buoyancy.hpp), heave added mass and
// implicit drag. See include/engine/scene/ocean.hpp (Buoyancy).

#include "ocean_buoyancy.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/physics/physics_world.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/ocean.hpp"

namespace engine::scene {

namespace {

// Sea water at 15 C (ITTC 2011 fresh / sea water properties).
constexpr float k_kinematic_viscosity = 1.19e-6F;

glm::vec3 scale_of(const Transform* t) {
    if (t == nullptr) return glm::vec3(1.0F);
    return {glm::length(glm::vec3(t->world[0])), glm::length(glm::vec3(t->world[1])),
            glm::length(glm::vec3(t->world[2]))};
}

// The hull's source, as physics_system built the body's shape (the entity's
// scale baked in): kind, collider shape and size; `ok` false when a collider
// hull has no collider.
struct HullSource {
    BuoyancyHull kind = BuoyancyHull::box;
    std::uint8_t shape = 0;
    glm::vec3    size{0.0F};
    bool         ok = false;
};

HullSource hull_source(const entt::registry& r, entt::entity e, const Buoyancy& b) {
    HullSource s;
    s.kind = b.hull;
    if (b.hull == BuoyancyHull::box) {
        s.size = b.half_extents;
        s.ok = true;
        return s;
    }
    const auto* col = r.try_get<Collider>(e);
    if (col == nullptr) return s;
    const glm::vec3 scale = scale_of(r.try_get<Transform>(e));
    s.shape = static_cast<std::uint8_t>(col->shape);
    switch (col->shape) {
    case ColliderShape::box:
        s.size = col->half_extents * scale;
        break;
    case ColliderShape::sphere:
        s.size = glm::vec3(col->half_extents.x * std::max({scale.x, scale.y, scale.z}), 0.0F, 0.0F);
        break;
    case ColliderShape::capsule:
        s.size = glm::vec3(col->half_extents.x * std::max(scale.x, scale.z), col->half_extents.y * scale.y, 0.0F);
        break;
    }
    s.ok = true;
    return s;
}

// The body's hull. A collider hull is built with the body: the entity's
// scale is read only when the body (or the authored hull fields) changed,
// as physics_system bakes it into the shape at creation. Re-reading it every
// tick would rebuild the hull whenever the transform written back from the
// body rounds its scale differently, which depends on the frame rate.
const water::HullMesh* ensure_hull(entt::registry& r, entt::entity e, const Buoyancy& b, std::uint32_t body,
                                   std::uint64_t world) {
    const float res = std::clamp(b.resolution_m, 0.02F, 50.0F);
    const auto* col = r.try_get<Collider>(e);
    BuoyancyRuntime::Key key;
    key.world = world;
    key.body = body;
    key.kind = b.hull;
    key.half_extents = b.hull == BuoyancyHull::box ? b.half_extents : glm::vec3(0.0F);
    key.collider_shape = col != nullptr ? static_cast<std::uint8_t>(col->shape) : std::uint8_t{0xFF};
    key.collider_half_extents = col != nullptr ? col->half_extents : glm::vec3(0.0F);
    key.resolution_m = res;
    auto* rt = r.try_get<BuoyancyRuntime>(e);
    if (rt != nullptr && rt->built && rt->key == key) return &rt->hull;
    const HullSource src = hull_source(r, e, b);
    if (!src.ok) return nullptr;
    if (rt == nullptr) rt = &r.emplace<BuoyancyRuntime>(e);
    if (src.kind == BuoyancyHull::box) {
        rt->hull = water::hull_box(src.size, res);
    } else {
        switch (static_cast<ColliderShape>(src.shape)) {
        case ColliderShape::box:
            rt->hull = water::hull_box(src.size, res);
            break;
        case ColliderShape::sphere:
            rt->hull = water::hull_sphere(src.size.x, res);
            break;
        case ColliderShape::capsule:
            rt->hull = water::hull_capsule(src.size.y, src.size.x, res);
            break;
        }
    }
    rt->key = key;
    rt->built = true;
    rt->slam.assign(rt->hull.indices.size() / 3, water::HullSlamState{});
    return &rt->hull;
}

} // namespace

void float_bodies(entt::registry& r, physics::PhysicsWorld& world, const Ocean& ocean, OceanRuntime& ort,
                  water::OceanSnapshot& snap, float level, float step_dt,
                  std::vector<water::OceanPrefetcher::Region>& regions) {
    const glm::vec3 gravity = world.gravity();
    const water::HullWater water{std::max(ocean.density_kg_m3, 0.0F), std::max(-gravity.y, 0.0F),
                                 k_kinematic_viscosity};
    water::HullScratch& scratch = ort.hull_scratch;
    // A body whose Buoyancy was removed keeps no hull.
    {
        auto orphans = r.view<BuoyancyRuntime>(entt::exclude<Buoyancy>);
        r.remove<BuoyancyRuntime>(orphans.begin(), orphans.end());
    }
    for (auto [e, b, rb] : r.view<const Buoyancy, const RigidBody>().each()) {
        if (rb.body == physics::PhysicsWorld::invalid_body || !world.is_dynamic(rb.body)) continue;
        const std::optional<physics::PhysicsWorld::BodyState> st = world.body_state(rb.body);
        if (!st || !(st->mass > 0.0F)) continue;
        const water::HullMesh* hull = ensure_hull(r, e, b, rb.body, world.instance_id());
        if (hull == nullptr || hull->indices.empty()) continue;
        // The wave height over every hull vertex (one tick's snapshot) and,
        // for wave-relative drag, the water's orbital velocity there at the
        // vertex's depth (R16.3); both from the same inverted source point.
        water::hull_offsets(*hull, st->rotation, scratch);
        const bool moving_water = b.wave_relative && snap.has_velocity();
        for (std::size_t i = 0; i < hull->vertices.size(); ++i) {
            const glm::vec3 p = st->position + scratch.offsets[i];
            const glm::vec2 x0 = snap.source(glm::vec2(p.x, p.z));
            scratch.depth[i] = level + snap.displacement(x0).y - p.y;
            if (moving_water) scratch.water_velocity[i] = snap.velocity_at_source(x0, scratch.depth[i]);
        }
        water::HullBody body;
        body.position = st->position;
        body.rotation = st->rotation;
        body.linear_velocity = st->linear_velocity;
        body.angular_velocity = st->angular_velocity;
        body.mass = st->mass;
        body.inverse_inertia = st->inverse_inertia;
        const water::HullCoefficients k{.pressure_scale = b.volume_scale,
                                        .pressure_drag = b.pressure_drag,
                                        .suction_drag = b.suction_drag,
                                        .skin_friction = b.skin_friction,
                                        .slamming = b.slamming,
                                        .slam_accel_max = b.slam_accel_max};
        auto& rt = r.get<BuoyancyRuntime>(e);
        const water::HullForces f = water::hull_forces(*hull, body, water, k, step_dt, scratch, rt.slam);
        rt.forces = f;
        rt.applied_force = glm::vec3(0.0F);
        rt.applied_torque = glm::vec3(0.0F);
        rt.added_mass = 0.0F;
        rt.step = world.step_count();
        // Next tick samples around here: the body moves a little in one tick.
        regions.push_back({glm::vec2(st->position.x, st->position.z),
                           hull->radius + glm::length(st->linear_velocity) * step_dt});
        if (!f.valid) continue;
        const glm::vec3 force = f.hydrostatic_force + f.drag_force;
        const glm::vec3 torque = f.hydrostatic_torque + f.drag_torque;
        // Added mass: the water the hull drags along, carried by the solver
        // for this step, so every force on the body (contacts, joints, loads
        // on deck as well as the water's) moves body and water together,
        // (m + m_a) a = F, while its weight stays m g. A force rescale could
        // only see the forces known here and floated loaded hulls too deep.
        const float added = std::max(b.added_mass, 0.0F) * water.density * f.submerged_volume;
        if (added > 0.0F) {
            world.set_added_mass(rb.body, added);
            rt.added_mass = added;
        }
        // Linear and angular drag, implicit (v / (1 + c dt) never overshoots).
        const float wet = f.submerged_fraction * step_dt;
        if (b.linear_drag > 0.0F && wet > 0.0F) {
            world.set_linear_velocity(rb.body, st->linear_velocity / (1.0F + b.linear_drag * wet));
        }
        if (b.angular_drag > 0.0F && wet > 0.0F) {
            world.set_angular_velocity(rb.body, st->angular_velocity / (1.0F + b.angular_drag * wet));
        }
        if (force != glm::vec3(0.0F)) world.add_force(rb.body, force, step_dt);
        if (torque != glm::vec3(0.0F)) world.add_torque(rb.body, torque, step_dt);
        rt.applied_force = force;
        rt.applied_torque = torque;
        // The waterline as foam stamps (R16.3): white water where the hull
        // moves through the water or hits it. Churn starts past 0.25 m/s of
        // horizontal motion through the water (a bobbing hull leaves none)
        // and is full at 2 m/s; a slam adds from a tenth of the hull's
        // weight to all of it.
        rt.wake.clear();
        rt.wake_time_s = ort.time_s;
        const glm::vec2 through = glm::vec2(st->linear_velocity.x - f.water_velocity.x,
                                            st->linear_velocity.z - f.water_velocity.z);
        const float weight = st->mass * water.gravity;
        const float slam = weight > 0.0F ? glm::length(f.slamming_force) / weight : 0.0F;
        const float moving = std::max((glm::length(through) - 0.25F) / 1.75F, 0.0F);
        const float slamming = std::max((slam - 0.1F) / 0.9F, 0.0F);
        const float churn = std::min(moving + slamming, 1.0F);
        if (churn > 0.0F) {
            const float half_width = std::max(0.5F, 0.12F * hull->length);
            const glm::vec2 at(st->position.x, st->position.z);
            for (std::size_t i = 0; i + 1 < scratch.waterline.size(); i += 2) {
                rt.wake.push_back({at + glm::vec2(scratch.waterline[i].x, scratch.waterline[i].z),
                                   at + glm::vec2(scratch.waterline[i + 1].x, scratch.waterline[i + 1].z),
                                   half_width, churn});
            }
        }
    }
}

} // namespace engine::scene
