// Inspector section: Follow Rig Input (ROADMAP G15.2; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "inspect.hpp"
#include "engine/scene/follow_rig.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::FollowRigInput> {
    static constexpr const char* title = "Follow Rig Input";
    static constexpr const char* codec = "follow_rig_input";
    static constexpr const char* icon = icon::person_standing;
    static constexpr bool property_grid = true;
    static void draw(entt::registry&, entt::entity, scene::FollowRigInput& in) {
        (void)ui::prop_text("Orbit", in.orbit, {.tooltip = "axis1d action, rate: positive turns right"}, true);
        (void)ui::prop_text("Pitch", in.pitch, {.tooltip = "axis1d action, rate: positive looks up"}, true);
        (void)ui::prop_text("Orbit delta", in.orbit_delta, {.tooltip = "axis1d action, per frame (mouse delta x)"}, true);
        (void)ui::prop_text("Pitch delta", in.pitch_delta, {.tooltip = "axis1d action, per frame (mouse delta y)"}, true);
        (void)ui::prop_text("Zoom", in.zoom, {.tooltip = "axis1d action, wheel steps; positive zooms in"}, true);
        ui::prop_separator("Speeds");
        (void)ui::prop_float("Orbit speed", in.orbit_speed_deg, {.speed = 1.0F, .min = 0.0F, .max = 3600.0F, .format = "%.0f°/s"});
        (void)ui::prop_float("Pitch speed", in.pitch_speed_deg, {.speed = 1.0F, .min = 0.0F, .max = 3600.0F, .format = "%.0f°/s"});
        (void)ui::prop_float("Degrees per unit", in.orbit_delta_deg,
                             {.speed = 0.01F, .min = -100.0F, .max = 100.0F, .format = "%.2f°"});
        (void)ui::prop_bool("Invert pitch", in.invert_pitch);
        (void)ui::prop_float("Zoom step", in.zoom_step, {.speed = 0.005F, .min = 1.001F, .max = 4.0F, .format = "%.3f"},
                             {.tooltip = "Distance factor per wheel step"});
    }
};

void register_follow_rig_input_inspector(InspectorRegistry& registry) {
    registry.add({.name = "follow_rig_input",
                  .order = 920,
                  .after = {"follow_rig"},
                  .icon = icon::person_standing,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::FollowRigInput>(state, r, e, true);
        }});
}

} // namespace engine::editor
