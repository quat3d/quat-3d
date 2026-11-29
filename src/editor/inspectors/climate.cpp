// Inspector section: Climate (ROADMAP S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "inspect.hpp"
#include "../season_panel.hpp"
#include "engine/weather/climate.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<weather::Climate> {
    static constexpr const char* title = "Climate";
    static constexpr const char* codec = "climate";
    static constexpr bool environment = true; // moves the other environment parts (A11.2)
    static constexpr const char* icon = icon::cloud;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& r, entt::entity e, weather::Climate& c) { draw_climate(r, e, c); }
};

void register_climate_inspector(InspectorRegistry& registry) {
    registry.add({.name = "climate",
                  .order = 1520,
                  .after = {"season"},
                  .icon = icon::cloud,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<weather::Climate>(state, r, e, true);
        }});
}

} // namespace engine::editor
