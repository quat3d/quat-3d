// Inspector section: Precipitation View (R13.2; ROADMAP S9: one file per
// component). Registered by the generated inspectors.cpp; see
// inspectors/inspect.hpp.

#include "engine/scene/precipitation_view.hpp"
#include "inspect.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::PrecipitationView> {
    static constexpr const char* title = "Precipitation View";
    static constexpr const char* codec = "precipitation_view";
    static constexpr const char* icon = icon::cloud;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& /*r*/, entt::entity /*e*/, scene::PrecipitationView& v) {
        (void)ui::prop_bool("Enabled", v.enabled,
                            {.tooltip = "Show rain and snow through this camera"});
        (void)ui::prop_float("Intensity", v.intensity,
                             {.speed = 0.01F, .min = 0.0F, .max = 2.0F, .format = "%.2fx",
                              .slider = true},
                             {.tooltip = "Multiplier on the render settings' intensity"});
        (void)ui::prop_float("Splashes", v.splashes,
                             {.speed = 0.01F, .min = 0.0F, .max = 2.0F, .format = "%.2fx",
                              .slider = true},
                             {.tooltip = "Multiplier on the splash and snow-puff density"});
    }
};

void register_precipitation_view_inspector(InspectorRegistry& registry) {
    registry.add({.name = "precipitation_view",
                  .order = 750,
                  .icon = icon::cloud,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::PrecipitationView>(state, r, e, true);
        }});
}

} // namespace engine::editor
