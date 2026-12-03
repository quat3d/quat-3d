#pragma once

// DebugOverlayRuntime — the app layer's debug overlay state (issue #277).
//
// One DebugOverlays toggle set, shared by the editor (viewport menu, Physics
// and Animation panels) and the remote endpoint (debug.overlays), plus the
// per-frame collection of the lines the renderer's debug-line pass draws. A
// render.screenshot that names its own overlays replaces the toggles for the
// frame it is captured from.

#include <optional>
#include <span>
#include <vector>

#include <entt/entity/fwd.hpp>

#include "engine/renderer/debug_line_pass.hpp"
#include "engine/scene/debug_lines.hpp"

namespace engine::nav {
class NavMesh;
}

namespace quat::app {

class DebugOverlayRuntime {
public:
    [[nodiscard]] engine::scene::DebugOverlays&       overlays() { return overlays_; }
    [[nodiscard]] const engine::scene::DebugOverlays& overlays() const { return overlays_; }

    // This frame's lines: `frame_override` (a screenshot's own overlays)
    // when set, else the toggles. `navmesh` may be null or unbaked. The span
    // stays valid until the next call.
    [[nodiscard]] std::span<const engine::renderer::DebugLine>
    collect(const entt::registry& registry, const engine::nav::NavMesh* navmesh,
            const std::optional<engine::scene::DebugOverlays>& frame_override);

private:
    engine::scene::DebugOverlays             overlays_;
    std::vector<engine::renderer::DebugLine> lines_;
    bool                                     warned_truncated_ = false;
};

} // namespace quat::app
