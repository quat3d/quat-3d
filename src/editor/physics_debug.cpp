#include "physics_debug.hpp"

#include <imgui.h>

#include "engine/scene/debug_lines.hpp"
#include "shell/panels.hpp"

namespace engine::editor {

void draw_physics_debug(scene::DebugOverlays* overlays, bool* build_navmesh_request,
                        const std::vector<std::pair<glm::vec3, glm::vec3>>* nav_edges,
                        const std::string* nav_status) {
    if (ImGui::Begin(shell::panel_window_name(shell::Panel::physics).c_str())) {
        if (overlays != nullptr) {
            ImGui::Checkbox("draw colliders", &overlays->colliders);
            ImGui::BeginDisabled(!overlays->colliders);
            ImGui::Checkbox("static", &overlays->static_bodies);
            ImGui::Checkbox("dynamic / kinematic", &overlays->dynamic_bodies);
            ImGui::Checkbox("sensors", &overlays->sensors);
            ImGui::EndDisabled();
        }
        ImGui::Separator();
        if (build_navmesh_request != nullptr &&
            ImGui::Button("Build navmesh", ImVec2(-1.0F, 0.0F))) {
            *build_navmesh_request = true;
        }
        if (overlays != nullptr) {
            ImGui::Checkbox("show navmesh", &overlays->navmesh);
            ImGui::Checkbox("show patrol routes", &overlays->routes);
        }
        if (nav_edges != nullptr && !nav_edges->empty()) {
            ImGui::Text("navmesh: %zu edges", nav_edges->size());
        } else {
            ImGui::TextDisabled("navmesh: none (agents stand still)");
        }
        if (nav_status != nullptr && !nav_status->empty()) {
            const bool failed = nav_status->starts_with("bake failed");
            ImGui::PushStyleColor(ImGuiCol_Text, failed ? ImVec4(1.0F, 0.4F, 0.3F, 1.0F)
                                                        : ImGui::GetStyleColorVec4(ImGuiCol_Text));
            ImGui::TextWrapped("%s", nav_status->c_str());
            ImGui::PopStyleColor();
        }
    }
    ImGui::End();
}

} // namespace engine::editor
