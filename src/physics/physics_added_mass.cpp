// PhysicsWorld::set_added_mass (ROADMAP R16.2): a fluid's added mass as the
// body's mass, inertia and gravity factor for one fixed step. See
// include/engine/physics/physics_world.hpp; shared internals in
// physics_world_impl.hpp.

#include <cmath>

#include "physics_world_impl.hpp"

namespace engine::physics {

void PhysicsWorld::set_added_mass(std::uint32_t body, float kg) {
    if (!impl_ || body == invalid_body || !(kg > 0.0F) || !std::isfinite(kg)) return;
    const JPH::BodyID id(body);
    impl_->restore_added_mass(id); // a second call replaces the first
    const JPH::BodyLockWrite lock(impl_->system.GetBodyLockInterface(), id);
    if (!lock.Succeeded()) return;
    JPH::Body& b = lock.GetBody();
    if (!b.IsInBroadPhase() || !b.IsDynamic()) return;
    JPH::MotionProperties* mp = b.GetMotionProperties();
    const float inverse_mass = mp->GetInverseMass();
    if (!(inverse_mass > 0.0F)) return;
    detail::AddedMassRecord rec;
    rec.body = id;
    rec.inverse_mass = inverse_mass;
    rec.inverse_inertia = mp->GetInverseInertiaDiagonal();
    rec.inertia_rotation = mp->GetInertiaRotation();
    rec.gravity_factor = mp->GetGravityFactor();
    // m / (m + kg): the inverse mass and inertia shrink by it, and the
    // gravity factor too, so the weight stays m g.
    const float mass = 1.0F / inverse_mass;
    const float scale = mass / (mass + kg);
    mp->SetInverseMass(inverse_mass * scale);
    mp->SetInverseInertia(rec.inverse_inertia * scale, rec.inertia_rotation);
    mp->SetGravityFactor(rec.gravity_factor * scale);
    impl_->added_masses.push_back(rec);
}

void PhysicsWorld::Impl::restore_added_mass(JPH::BodyID body) {
    for (auto it = added_masses.begin(); it != added_masses.end(); ++it) {
        if (it->body != body) continue;
        const JPH::BodyLockWrite lock(system.GetBodyLockInterface(), body);
        // Whatever the motion type now (a body made kinematic since keeps
        // its motion properties for when it turns dynamic again).
        JPH::MotionProperties* mp = lock.Succeeded() ? lock.GetBody().GetMotionPropertiesUnchecked() : nullptr;
        if (mp != nullptr) {
            mp->SetInverseMass(it->inverse_mass);
            mp->SetInverseInertia(it->inverse_inertia, it->inertia_rotation);
            mp->SetGravityFactor(it->gravity_factor);
        }
        added_masses.erase(it);
        return;
    }
}

void PhysicsWorld::Impl::restore_added_mass() {
    for (const detail::AddedMassRecord& rec : added_masses) {
        const JPH::BodyLockWrite lock(system.GetBodyLockInterface(), rec.body);
        JPH::MotionProperties* mp = lock.Succeeded() ? lock.GetBody().GetMotionPropertiesUnchecked() : nullptr;
        if (mp == nullptr) continue;
        mp->SetInverseMass(rec.inverse_mass);
        mp->SetInverseInertia(rec.inverse_inertia, rec.inertia_rotation);
        mp->SetGravityFactor(rec.gravity_factor);
    }
    added_masses.clear();
}

} // namespace engine::physics
