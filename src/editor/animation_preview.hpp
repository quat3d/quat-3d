#pragma once

// Animation preview panel (Phase 9, Slice 9.6). Private editor header.

#include <entt/entity/entity.hpp>
#include <glm/glm.hpp>

#include "engine/editor/editor.hpp" // AnimationPreviewState

namespace engine::scene {
class Scene;
}

namespace engine::editor {

// Draws the "Animation" window for the selected entity's Animator (timeline
// scrubber, play/pause, loop, speed) and the skeleton overlay toggle
// (`overlays`, may be null; the renderer draws the bones, #277).
void draw_animation_preview(scene::Scene& scene, entt::entity selected,
                            AnimationPreviewState& state, scene::DebugOverlays* overlays);

} // namespace engine::editor
