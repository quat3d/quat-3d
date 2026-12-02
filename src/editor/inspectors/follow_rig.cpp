// Inspector section: Follow Rig (ROADMAP G15.2; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include <cmath>
#include <cstdio>

#include "inspect.hpp"
#include "engine/scene/follow_rig.hpp"

namespace engine::editor {

namespace {

constexpr ui::DragSpec k_deg{.speed = 0.5F, .min = -89.0F, .max = 89.0F, .format = "%.1f°"};
constexpr ui::DragSpec k_halflife{.speed = 0.005F, .min = 0.0F, .max = 10.0F, .format = "%.3f s"};
constexpr ui::DragSpec k_metres{.speed = 0.05F, .min = 0.01F, .max = 10000.0F, .format = "%.2f m"};
constexpr ui::DragSpec k_offset{.speed = 0.02F, .min = -10000.0F, .max = 10000.0F, .format = "%.2f m"};

void draw_follow_rig(scene::FollowRig& rig) {
    // The name is what scene files keep; the system re-resolves it.
    if (ui::prop_text("Target", rig.target_name, {.tooltip = "Name of the entity to follow (unique)"}, true)) {
        rig.target = entt::null;
    }
    (void)ui::prop_vec3("Pivot offset", rig.pivot_offset, {.speed = 0.02F, .format = "%.2f"},
                        {.tooltip = "Orbit centre in the target's frame (over the head: 0, 1.6, 0)"});
    (void)ui::prop_float("Shoulder", rig.shoulder_offset, k_offset,
                         {.tooltip = "Camera-right offset; negative for the left shoulder"});
    (void)ui::prop_float("Look height", rig.look_height, k_offset, {.tooltip = "Aim this far above the pivot"});

    ui::prop_separator("Orbit");
    (void)ui::prop_float("Yaw", rig.yaw_deg, {.speed = 0.5F, .format = "%.1f°"},
                         {.tooltip = "Heading: 0 looks along +X, -90 along -Z"});
    (void)ui::prop_float("Pitch", rig.pitch_deg, k_deg, {.tooltip = "Negative looks down"});
    (void)ui::prop_float("Distance", rig.distance, k_metres);
    (void)ui::prop_float("Min distance", rig.min_distance, k_metres);
    (void)ui::prop_float("Max distance", rig.max_distance, k_metres);
    (void)ui::prop_float("Min pitch", rig.min_pitch_deg, k_deg);
    (void)ui::prop_float("Max pitch", rig.max_pitch_deg, k_deg);

    ui::prop_separator("Feel");
    (void)ui::prop_float("Position half-life", rig.position_halflife_s, k_halflife,
                         {.tooltip = "Horizontal smoothing of the pivot"});
    (void)ui::prop_float("Vertical half-life", rig.vertical_halflife_s, k_halflife,
                         {.tooltip = "Vertical smoothing of the pivot (jumps)"});
    (void)ui::prop_float("Rotation half-life", rig.rotation_halflife_s, k_halflife);
    (void)ui::prop_float("Zoom half-life", rig.zoom_halflife_s, k_halflife);
    (void)ui::prop_float("Shoulder half-life", rig.shoulder_halflife_s, k_halflife);
    (void)ui::prop_float("Look-ahead", rig.look_ahead_s, {.speed = 0.01F, .min = 0.0F, .max = 10.0F, .format = "%.2f s"},
                         {.tooltip = "Lead the target by its velocity times this"});
    (void)ui::prop_float("Look-ahead max", rig.look_ahead_max, {.speed = 0.05F, .min = 0.0F, .max = 100.0F, .format = "%.2f m"});
    (void)ui::prop_float("Snap distance", rig.snap_distance, {.speed = 0.1F, .min = 0.01F, .max = 1.0e6F, .format = "%.1f m"},
                         {.tooltip = "A target jump farther than this cuts instead of gliding"});
    (void)ui::prop_bool("Focus lens", rig.focus_lens,
                        {.tooltip = "Keep the camera's depth of field focused on the aim point"});

    ui::prop_separator("Collision");
    (void)ui::prop_bool("Collision", rig.collision, {.tooltip = "Sphere-cast from the pivot; pull in on a hit"});
    if (rig.collision) {
        (void)ui::prop_float("Radius", rig.collision_radius, {.speed = 0.01F, .min = 0.0F, .max = 10.0F, .format = "%.2f m"});
        (void)ui::prop_float("Too close##collision", rig.collision_min_distance,
                             {.speed = 0.01F, .min = 0.0F, .max = 100.0F, .format = "%.2f m"},
                             {.tooltip = "Closer than this, the rig reports too_close (fade the target)"});
        (void)ui::prop_float("Ease-out half-life", rig.collision_ease_out_halflife_s, k_halflife,
                             {.tooltip = "How fast the camera returns once the obstruction clears"});
    }

    if (rig.state.valid) {
        ui::prop_separator("Now");
        char buf[96];
        std::snprintf(buf, sizeof(buf), "yaw %.1f°  pitch %.1f°  %.2f m%s", static_cast<double>(rig.state.yaw_deg),
                      static_cast<double>(rig.state.pitch_deg), static_cast<double>(rig.state.distance),
                      rig.state.blocked ? " (blocked)" : "");
        ui::prop_value("Pose", buf, "The damped pose after collision", true);
    }
}

} // namespace

template <>
struct ComponentInspector<scene::FollowRig> {
    static constexpr const char* title = "Follow Rig";
    static constexpr const char* codec = "follow_rig";
    static constexpr const char* icon = icon::person_standing;
    static constexpr bool property_grid = true;
    static void draw(entt::registry&, entt::entity, scene::FollowRig& rig) { draw_follow_rig(rig); }
};

void register_follow_rig_inspector(InspectorRegistry& registry) {
    registry.add({.name = "follow_rig",
                  .order = 820,
                  .after = {"camera"},
                  .icon = icon::person_standing,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::FollowRig>(state, r, e, true);
        }});
}

} // namespace engine::editor
