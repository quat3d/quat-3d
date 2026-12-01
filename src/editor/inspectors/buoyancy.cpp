// Inspector section: Buoyancy (ROADMAP R16.1; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "engine/scene/ocean.hpp"
#include "inspect.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::Buoyancy> {
    static constexpr const char* title = "Buoyancy";
    static constexpr const char* codec = "buoyancy";
    static constexpr const char* icon = icon::cuboid;
    static constexpr bool property_grid = true;
    static void draw(entt::registry&, entt::entity, scene::Buoyancy& b) {
        const scene::Buoyancy d{};
        (void)ui::prop_vec3("Hull half extents", b.half_extents,
                            {.speed = 0.01F, .min = 0.001F, .max = 500.0F, .format = "%.2f m"},
                            {.reset = d.half_extents,
                             .tooltip = "Box around the centre of mass that displaces water"});
        (void)ui::prop_int("Samples", b.samples, {.min = 1, .max = 8},
                           {.reset = d.samples, .tooltip = "Cells per horizontal axis"});
        (void)ui::prop_float("Drag", b.drag, {.speed = 0.01F, .min = 0.0F, .max = 50.0F, .format = "%.2f /s"},
                             {.reset = d.drag, .tooltip = "Velocity damping when fully submerged"});
        (void)ui::prop_float("Volume scale", b.volume_scale, {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = d.volume_scale, .tooltip = "Below 1 the hull sits deeper"});
    }
};

void register_buoyancy_inspector(InspectorRegistry& registry) {
    registry.add({.name = "buoyancy",
                  .order = 1570,
                  .icon = icon::cuboid,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::Buoyancy>(state, r, e, true);
        }});
}

} // namespace engine::editor
