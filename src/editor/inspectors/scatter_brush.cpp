// Inspector section: ScatterBrush (ROADMAP R9.5; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "inspect.hpp"
#include "../scatter_inspector.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::ScatterBrush> {
    static constexpr const char* title = "Scatter brush";
    static constexpr const char* codec = "scatter_brush";
    static constexpr const char* icon = icon::brush;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& r, entt::entity e, scene::ScatterBrush& b) {
        draw_scatter_brush(r, e, b);
        draw_scatter_status(r, e);
    }
};

void register_scatter_brush_inspector(InspectorRegistry& registry) {
    registry.add({.name = "scatter_brush",
                  .order = 1720,
                  .after = {"instanced_mesh"},
                  .icon = icon::brush,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::ScatterBrush>(state, r, e, true);
        }});
}

} // namespace engine::editor
