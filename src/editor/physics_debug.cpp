#include "physics_debug.hpp"

#include <string>

#include <imgui.h>

#include "engine/scene/debug_lines.hpp"
#include "shell/panels.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

// Collider wireframes and which kinds of body they cover.
void draw_collider_overlays(scene::DebugOverlays& overlays, const scene::DebugOverlays& defaults) {
    if (!ui::section_header("Colliders")) return;
    if (!ui::begin_property_grid("physics-colliders")) return;
    (void)ui::prop_bool("Draw colliders", overlays.colliders,
                        {.reset = defaults.colliders,
                         .tooltip = "Collider wireframes over the viewport and in screenshots"});
    ImGui::BeginDisabled(!overlays.colliders);
    (void)ui::prop_bool("Static", overlays.static_bodies,
                        {.reset = defaults.static_bodies,
                         .tooltip = "Colliders without a Rigid Body, or with a static one"});
    (void)ui::prop_bool("Dynamic / kinematic", overlays.dynamic_bodies,
                        {.reset = defaults.dynamic_bodies});
    (void)ui::prop_bool("Sensors", overlays.sensors,
                        {.reset = defaults.sensors, .tooltip = "Trigger volumes"});
    ImGui::EndDisabled();
    ui::end_property_grid();
}

// The navmesh bake, its overlay toggles and the bake's result.
void draw_navigation(scene::DebugOverlays* overlays, bool* build_navmesh_request,
                     const std::vector<std::pair<glm::vec3, glm::vec3>>* nav_edges,
                     const std::string* nav_status, const scene::DebugOverlays& defaults) {
    if (!ui::section_header("Navigation")) return;
    if (build_navmesh_request != nullptr &&
        ui::button("Build navmesh", ui::ButtonKind::primary, ImVec2(-1.0F, 0.0F))) {
        *build_navmesh_request = true;
    }
    if (!ui::begin_property_grid("physics-navigation")) return;
    if (overlays != nullptr) {
        (void)ui::prop_bool("Show navmesh", overlays->navmesh, {.reset = defaults.navmesh});
        (void)ui::prop_bool("Show patrol routes", overlays->routes, {.reset = defaults.routes});
    }
    if (nav_edges != nullptr && !nav_edges->empty()) {
        ui::prop_value("Navmesh", std::to_string(nav_edges->size()) + " edges");
    } else {
        ui::prop_value("Navmesh", "none (agents stand still)");
    }
    if (nav_status != nullptr && !nav_status->empty()) {
        const bool failed = nav_status->starts_with("bake failed");
        ui::prop_note(nav_status->c_str(), failed ? ui::tokens().error : ui::tokens().text_secondary);
    }
    ui::end_property_grid();
}

} // namespace

void draw_physics_debug(scene::DebugOverlays* overlays, bool* build_navmesh_request,
                        const std::vector<std::pair<glm::vec3, glm::vec3>>* nav_edges,
                        const std::string* nav_status) {
    if (ImGui::Begin(shell::panel_window_name(shell::Panel::physics).c_str())) {
        const scene::DebugOverlays defaults{};
        if (overlays != nullptr) draw_collider_overlays(*overlays, defaults);
        draw_navigation(overlays, build_navmesh_request, nav_edges, nav_status, defaults);
    }
    ImGui::End();
}

} // namespace engine::editor
