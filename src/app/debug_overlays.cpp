// DebugOverlayRuntime — see debug_overlays.hpp.

#include "debug_overlays.hpp"


#include <entt/entity/registry.hpp>

#include "engine/nav/navmesh.hpp"

namespace quat::app {

std::span<const engine::renderer::DebugLine>
DebugOverlayRuntime::collect(const entt::registry& registry, const engine::nav::NavMesh* navmesh,
                             const std::optional<engine::scene::DebugOverlays>& frame_override) {
    lines_.clear();
    const engine::scene::DebugOverlays& o = frame_override ? *frame_override : overlays_;
    if (!o.any()) return {};
    engine::scene::DebugLineInput in;
    if (navmesh != nullptr && navmesh->valid()) in.nav_edges = navmesh->debug_edges();
    in.max_segments = engine::renderer::DebugLinePass::k_max_lines;
    const engine::scene::DebugLines collected = engine::scene::collect_debug_lines(registry, o, in);
    lines_.reserve(collected.segments.size());
    for (const engine::scene::DebugSegment& s : collected.segments) {
        lines_.push_back({s.a, s.rgba, s.b, 0.0F});
    }
    return lines_;
}

} // namespace quat::app
