// Inspector section: Visibility (E8.4b; ROADMAP S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "inspect.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::Visibility> {
    static constexpr const char* title = "Visibility";
    static constexpr const char* codec = "visibility";
    static constexpr const char* icon = icon::eye;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& /*registry*/, entt::entity /*entity*/,
                     scene::Visibility& v) {
        (void)ui::prop_bool("Visible", v.visible,
                            {.reset = true,
                             .tooltip = "Off hides this entity and its children (drawn paths follow in E8.4b2)"});
        (void)ui::prop_bool("Enabled", v.enabled,
                            {.reset = true,
                             .tooltip = "Off also stops simulating this entity and its children (follows in E8.4b3)"});
    }
};

void register_visibility_inspector(InspectorRegistry& registry) {
    registry.add({.name = "visibility",
                  .order = 2980, // the codec's order: sections follow their components
                  .icon = icon::eye,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::Visibility>(state, r, e, true);
        }});
}

} // namespace engine::editor
