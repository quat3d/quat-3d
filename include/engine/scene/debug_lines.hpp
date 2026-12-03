#pragma once

// Debug overlay geometry (issue #277): the world-space wireframes the
// renderer's debug-line pass draws over the frame, so they appear in the
// editor viewport, in non-editor builds and in render.screenshot alike, and
// the remote debug.shapes query returns as data.
//
// Collection runs on the CPU, and only while some overlay is on: the inputs
// (collider shapes, the baked navmesh's edge list, skinning matrices) already
// live there, the segment counts are modest, and with every overlay off it
// costs nothing.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

namespace engine::scene {

// Which overlays are drawn. Lives outside the ECS (app layer state the editor
// toggles and the remote endpoint reads and writes).
struct DebugOverlays {
    bool colliders = false;
    bool static_bodies = true;  // colliders without a RigidBody, or static ones
    bool dynamic_bodies = true; // dynamic and kinematic bodies
    bool sensors = true;        // trigger volumes
    bool navmesh = false;       // the baked navmesh's polygon edges
    bool joints = false;        // skeleton bones of skinned meshes
    bool routes = false;        // PatrolRoute polylines

    [[nodiscard]] bool any() const noexcept { return colliders || navmesh || joints || routes; }
    bool operator==(const DebugOverlays&) const = default;
};

// The kind of thing a segment belongs to.
enum class DebugShapeKind : std::uint8_t { collider, navmesh, joint, route };

// One world-space line segment. `rgba` packs 8-bit channels as
// r | g << 8 | b << 16 | a << 24 (unpackUnorm4x8 order).
struct DebugSegment {
    glm::vec3      a{0.0F};
    glm::vec3      b{0.0F};
    std::uint32_t  rgba = 0;
    std::uint32_t  entity = 0xFFFFFFFFU; // entt id of the owner (none for navmesh)
    DebugShapeKind kind = DebugShapeKind::collider;
};

struct DebugLines {
    std::vector<DebugSegment> segments;
    bool                      truncated = false; // stopped at max_segments
};

struct DebugLineInput {
    // The baked navmesh's edges (nav::NavMesh::debug_edges()); empty if none.
    std::span<const std::pair<glm::vec3, glm::vec3>> nav_edges;
    // Only this entity's shapes (navmesh edges belong to no entity and are
    // left out when set).
    std::optional<entt::entity> only;
    std::size_t                 max_segments = 200'000;
};

// Overlay colours (rgba, see DebugSegment), shared with the docs.
inline constexpr std::uint32_t k_debug_static_rgba = 0xC85ADC5AU;  // green
inline constexpr std::uint32_t k_debug_dynamic_rgba = 0xC8FFAA50U; // blue
inline constexpr std::uint32_t k_debug_sensor_rgba = 0xC828DCFFU;  // yellow
inline constexpr std::uint32_t k_debug_navmesh_rgba = 0xC8DCDC3CU; // cyan
inline constexpr std::uint32_t k_debug_bone_rgba = 0xDC20C4FFU;    // amber
inline constexpr std::uint32_t k_debug_joint_rgba = 0xDCFFFFFFU;   // white
inline constexpr std::uint32_t k_debug_route_rgba = 0xDCE650E6U;   // magenta

[[nodiscard]] DebugLines collect_debug_lines(const entt::registry& registry,
                                             const DebugOverlays& overlays,
                                             const DebugLineInput& input = {});

} // namespace engine::scene
