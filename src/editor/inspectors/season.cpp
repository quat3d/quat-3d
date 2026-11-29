// Inspector section: Season (ROADMAP S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "inspect.hpp"
#include "../season_panel.hpp"
#include "engine/scene/season.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::SeasonState> {
    static constexpr const char* title = "Season";
    static constexpr const char* codec = "season";
    static constexpr bool environment = true; // moves the other environment parts (A11.2)
    static constexpr const char* icon = icon::leaf;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& r, entt::entity e, scene::SeasonState& s) { draw_season(r, e, s); }
};

void register_season_inspector(InspectorRegistry& registry) {
    registry.add({.name = "season",
                  .order = 1510,
                  .after = {"world_clock"},
                  .icon = icon::leaf,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::SeasonState>(state, r, e, true);
        }});
}

} // namespace engine::editor
