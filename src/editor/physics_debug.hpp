#pragma once

// Physics panel (Phase 9, Slice 9.7). Private editor header.
//
// The panel's toggles drive the renderer's debug overlays (#277): collider
// wireframes and the navmesh are drawn by the debug-line pass over the
// viewport (and into screenshots), not here.

#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

namespace engine::scene {
struct DebugOverlays;
}

namespace engine::editor {

// Draws the "Physics" window: overlay toggles, the navmesh bake button and
// its status. `overlays` may be null (no toggles shown).
void draw_physics_debug(scene::DebugOverlays* overlays, bool* build_navmesh_request,
                        const std::vector<std::pair<glm::vec3, glm::vec3>>* nav_edges,
                        const std::string* nav_status);

} // namespace engine::editor
