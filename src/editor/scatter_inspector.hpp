#pragma once

// Inspector UI of the R9.5 scatter data (private editor header): a Scatter's
// curve / surface domain, ScatterMasks and ScatterBrush. Called from
// draw_scatter (inspector_world.cpp) and the inspectors/scatter_*.cpp
// sections. Actions (undo, clear) go through engine/scene/scatter.hpp, which
// the remote API and Lua share.

#include <entt/entity/registry.hpp>

#include "engine/scene/components.hpp"

namespace engine::editor {

void draw_scatter_curve(scene::ScatterCurve& c);
void draw_scatter_surface(scene::ScatterSurface& s);
void draw_scatter_masks(scene::ScatterMasks& m);
void draw_scatter_brush(const entt::registry& r, entt::entity e, scene::ScatterBrush& b);
// The last generation's warning (no matching spline, unknown mesh), if any.
void draw_scatter_status(const entt::registry& r, entt::entity e);

} // namespace engine::editor
