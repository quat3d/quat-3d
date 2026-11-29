// Inspector section: Spline (ROADMAP G18; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "inspect.hpp"
#include "../spline_gizmo.hpp"
#include "engine/scene/spline.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::Spline> {
    static constexpr const char* title = "Spline";
    static constexpr const char* codec = "spline";
    static constexpr const char* icon = icon::route;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& r, entt::entity e, scene::Spline& s) { draw_spline_inspector(r, e, s); }
};

void register_spline_inspector(InspectorRegistry& registry) {
    registry.add({.name = "spline",
                  .order = 950,
                  .icon = icon::route,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::Spline>(state, r, e, true);
        }});
}

} // namespace engine::editor
