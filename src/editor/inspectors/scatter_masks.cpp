// Inspector section: ScatterMasks (ROADMAP R9.5; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "inspect.hpp"
#include "../scatter_inspector.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::ScatterMasks> {
    static constexpr const char* title = "Scatter masks";
    static constexpr const char* codec = "scatter_masks";
    static constexpr const char* icon = icon::route;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& /*r*/, entt::entity /*e*/, scene::ScatterMasks& m) { draw_scatter_masks(m); }
};

void register_scatter_masks_inspector(InspectorRegistry& registry) {
    registry.add({.name = "scatter_masks",
                  .order = 1710,
                  .after = {"scatter"},
                  .icon = icon::route,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::ScatterMasks>(state, r, e, true);
        }});
}

} // namespace engine::editor
