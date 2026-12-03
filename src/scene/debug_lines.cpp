// Debug overlay geometry — see engine/scene/debug_lines.hpp.

#include "engine/scene/debug_lines.hpp"

#include <array>
#include <cmath>
#include <unordered_map>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

#include "engine/animation/skeleton.hpp"
#include "engine/scene/components.hpp"

namespace engine::scene {

namespace {

constexpr int   k_circle_segments = 24;
constexpr float k_nav_lift = 0.05F;     // navmesh edges sit 5 cm above the surface
constexpr float k_route_lift = 0.15F;   // patrol routes float above the ground
constexpr float k_marker_size = 0.08F;  // half size of a route point's cross
constexpr float k_joint_marker = 0.02F; // half size of a joint's cross

// Appends segments while the budget lasts; once it is spent, every further
// add only marks the result truncated.
class Sink {
public:
    Sink(DebugLines& out, std::size_t max) : out_(out), max_(max) {}

    void add(const glm::vec3& a, const glm::vec3& b, std::uint32_t rgba, std::uint32_t entity,
             DebugShapeKind kind) {
        if (out_.segments.size() >= max_) {
            out_.truncated = true;
            return;
        }
        out_.segments.push_back(DebugSegment{a, b, rgba, entity, kind});
    }
    // True (and the result marked truncated) once the budget is spent: lets
    // a loop stop instead of walking the rest of the scene for nothing.
    [[nodiscard]] bool exhausted() {
        if (out_.segments.size() < max_) return false;
        out_.truncated = true;
        return true;
    }

private:
    DebugLines& out_;
    std::size_t max_;
};

// Shapes of one owner in one colour, transformed by `world`.
struct Painter {
    Sink&            sink;
    const glm::mat4& world;
    std::uint32_t    rgba;
    std::uint32_t    entity;
    DebugShapeKind   kind;

    [[nodiscard]] glm::vec3 to_world(const glm::vec3& local) const {
        return glm::vec3(world * glm::vec4(local, 1.0F));
    }
    void line_local(const glm::vec3& a, const glm::vec3& b) const {
        sink.add(to_world(a), to_world(b), rgba, entity, kind);
    }

    void box(const glm::vec3& half, const glm::vec3& offset) const {
        std::array<glm::vec3, 8> corners;
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 local((i & 1) != 0 ? half.x : -half.x, (i & 2) != 0 ? half.y : -half.y,
                                  (i & 4) != 0 ? half.z : -half.z);
            corners[static_cast<std::size_t>(i)] = to_world(local + offset);
        }
        // Corner i has x from bit 0, y from bit 1, z from bit 2: the 12 edges
        // join corners that differ in exactly one bit.
        for (int i = 0; i < 8; ++i) {
            for (int bit = 1; bit < 8; bit <<= 1) {
                if ((i & bit) == 0) {
                    sink.add(corners[static_cast<std::size_t>(i)],
                             corners[static_cast<std::size_t>(i | bit)], rgba, entity, kind);
                }
            }
        }
    }

    // Circle of `radius` around `centre` in the local plane spanned by u, v.
    void circle(const glm::vec3& centre, const glm::vec3& u, const glm::vec3& v,
                float radius) const {
        glm::vec3 prev = to_world(centre + u * radius);
        for (int i = 1; i <= k_circle_segments; ++i) {
            const float a = glm::two_pi<float>() * static_cast<float>(i) /
                            static_cast<float>(k_circle_segments);
            const glm::vec3 point = to_world(centre + (u * std::cos(a) + v * std::sin(a)) * radius);
            sink.add(prev, point, rgba, entity, kind);
            prev = point;
        }
    }

    void sphere(const glm::vec3& centre, float radius) const {
        circle(centre, {1, 0, 0}, {0, 1, 0}, radius);
        circle(centre, {1, 0, 0}, {0, 0, 1}, radius);
        circle(centre, {0, 1, 0}, {0, 0, 1}, radius);
    }

    // Y-up capsule: two spheres joined by four side lines.
    void capsule(const glm::vec3& offset, float half_height, float radius) const {
        const glm::vec3 top = offset + glm::vec3(0, half_height, 0);
        const glm::vec3 bottom = offset - glm::vec3(0, half_height, 0);
        sphere(top, radius);
        sphere(bottom, radius);
        for (const glm::vec3 dir : {glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1),
                                    glm::vec3(0, 0, -1)}) {
            line_local(top + dir * radius, bottom + dir * radius);
        }
    }
};

// A small axis-aligned cross at `p` (world space), marking a point.
void cross(Sink& sink, const glm::vec3& p, float size, std::uint32_t rgba, std::uint32_t entity,
           DebugShapeKind kind) {
    sink.add(p - glm::vec3(size, 0, 0), p + glm::vec3(size, 0, 0), rgba, entity, kind);
    sink.add(p - glm::vec3(0, size, 0), p + glm::vec3(0, size, 0), rgba, entity, kind);
    sink.add(p - glm::vec3(0, 0, size), p + glm::vec3(0, 0, size), rgba, entity, kind);
}

[[nodiscard]] bool selected(const DebugLineInput& in, entt::entity e) {
    return !in.only || *in.only == e;
}

void colliders(const entt::registry& r, const DebugOverlays& o, const DebugLineInput& in,
               Sink& sink) {
    for (auto [e, transform, collider] : r.view<const Transform, const Collider>().each()) {
        if (!selected(in, e)) continue;
        const auto* body = r.try_get<RigidBody>(e);
        const bool  is_static = body == nullptr || body->motion == BodyMotion::static_body;
        std::uint32_t rgba = 0;
        if (collider.is_sensor) {
            if (!o.sensors) continue;
            rgba = k_debug_sensor_rgba;
        } else if (is_static) {
            if (!o.static_bodies) continue;
            rgba = k_debug_static_rgba;
        } else {
            if (!o.dynamic_bodies) continue;
            rgba = k_debug_dynamic_rgba;
        }
        if (sink.exhausted()) return;
        const Painter p{sink, transform.world, rgba, entt::to_integral(e),
                        DebugShapeKind::collider};
        switch (collider.shape) {
        case ColliderShape::box: p.box(collider.half_extents, collider.offset); break;
        case ColliderShape::sphere: p.sphere(collider.offset, collider.half_extents.x); break;
        case ColliderShape::capsule:
            p.capsule(collider.offset, collider.half_extents.y, collider.half_extents.x);
            break;
        }
    }
}

void navmesh(const DebugLineInput& in, Sink& sink) {
    if (in.only) return; // the navmesh belongs to no entity
    const glm::vec3 lift(0.0F, k_nav_lift, 0.0F);
    for (const auto& [a, b] : in.nav_edges) {
        sink.add(a + lift, b + lift, k_debug_navmesh_rgba, 0xFFFFFFFFU, DebugShapeKind::navmesh);
    }
}

// Per skeleton: each joint's bind-world origin, glm::inverse(inverse_bind)[3].
using BindOriginCache =
    std::unordered_map<const animation::SkeletonAsset*, std::vector<glm::vec4>>;

const std::vector<glm::vec4>& bind_origins(BindOriginCache& cache,
                                           const animation::SkeletonAsset& skeleton) {
    auto [it, inserted] = cache.try_emplace(&skeleton);
    if (inserted) {
        it->second.reserve(skeleton.joints.size());
        for (const animation::Joint& j : skeleton.joints) {
            it->second.push_back(glm::inverse(j.inverse_bind)[3]);
        }
    }
    return it->second;
}

// Bones (parent -> child) and a small cross per joint. joint_matrices are
// skinning matrices (joint world * inverse bind), so undoing the inverse bind
// leaves each joint's current world transform.
void joints(const entt::registry& r, const DebugLineInput& in, Sink& sink) {
    BindOriginCache bind_cache;
    for (auto [e, skinned] : r.view<const SkinnedMesh>().each()) {
        if (!selected(in, e)) continue;
        if (!skinned.skeleton.valid() || !skinned.skeleton.is_loaded()) continue;
        const animation::SkeletonAsset& skeleton = *skinned.skeleton;
        if (skeleton.joints.empty() || skinned.joint_matrices.size() != skeleton.joints.size()) {
            continue;
        }
        // Joint world position = skinning matrix * (inverse bind)^-1 applied
        // to the origin, i.e. the bind-world matrix's translation column.
        // That column depends on the skeleton alone, so entities sharing a
        // skeleton (a crowd) reuse one set of inversions per collection.
        const std::vector<glm::vec4>& bind_origin = bind_origins(bind_cache, skeleton);
        std::vector<glm::vec3>        positions(skeleton.joints.size());
        for (std::size_t i = 0; i < skeleton.joints.size(); ++i) {
            positions[i] = glm::vec3(skinned.joint_matrices[i] * bind_origin[i]);
        }
        const std::uint32_t id = entt::to_integral(e);
        for (std::size_t i = 0; i < skeleton.joints.size(); ++i) {
            cross(sink, positions[i], k_joint_marker, k_debug_joint_rgba, id,
                  DebugShapeKind::joint);
            const int parent = skeleton.joints[i].parent;
            if (parent >= 0 && static_cast<std::size_t>(parent) < positions.size()) {
                sink.add(positions[static_cast<std::size_t>(parent)], positions[i],
                         k_debug_bone_rgba, id, DebugShapeKind::joint);
            }
        }
    }
}

void routes(const entt::registry& r, const DebugLineInput& in, Sink& sink) {
    const glm::vec3 lift(0.0F, k_route_lift, 0.0F);
    for (auto [e, route] : r.view<const PatrolRoute>().each()) {
        if (!selected(in, e)) continue;
        const std::uint32_t id = entt::to_integral(e);
        const auto&         pts = route.points;
        for (std::size_t i = 0; i < pts.size(); ++i) {
            cross(sink, pts[i] + lift, k_marker_size, k_debug_route_rgba, id,
                  DebugShapeKind::route);
            if (i + 1 < pts.size()) {
                sink.add(pts[i] + lift, pts[i + 1] + lift, k_debug_route_rgba, id,
                         DebugShapeKind::route);
            } else if (route.loop && pts.size() > 2) {
                sink.add(pts[i] + lift, pts[0] + lift, k_debug_route_rgba, id,
                         DebugShapeKind::route);
            }
        }
    }
}

} // namespace

DebugLines collect_debug_lines(const entt::registry& registry, const DebugOverlays& overlays,
                               const DebugLineInput& input) {
    DebugLines out;
    Sink       sink(out, input.max_segments);
    if (overlays.colliders) colliders(registry, overlays, input, sink);
    if (overlays.navmesh) navmesh(input, sink);
    if (overlays.joints) joints(registry, input, sink);
    if (overlays.routes) routes(registry, input, sink);
    return out;
}

} // namespace engine::scene
