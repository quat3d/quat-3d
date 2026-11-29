#pragma once
// Reporting in-place editor edits to the scene change log (A11.2). Widgets
// write components directly, bypassing the codec, so the editor reports
// them itself. ImGui marks a group edited only while an edited widget holds
// the active id; checkboxes and combo / popup selections finish their edit
// after it is cleared, so on frames with click or key input the state's
// codec encoding is compared too.

#include <entt/entity/fwd.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>

#include "engine/scene/scene_changes.hpp"

namespace engine::editor {

// A frame whose input can finish an edit that IsItemEdited() misses.
[[nodiscard]] inline bool edit_input_frame() {
    const ImGuiIO& io = ImGui::GetIO();
    return io.MouseReleased[ImGuiMouseButton_Left] || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
           ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
           ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
}

// The codec encodings of the environment parts (scene::environment_parts).
[[nodiscard]] nlohmann::json environment_snapshot(const entt::registry& registry);

// Draw `draw` (widgets editing the world clock, sun, season or weather) and
// report every environment part when it edited one.
template <class Draw>
void report_environment_edits(entt::registry& registry, Draw&& draw) {
    const bool           input = edit_input_frame();
    const nlohmann::json before = input ? environment_snapshot(registry) : nlohmann::json();
    ImGui::BeginGroup();
    draw();
    ImGui::EndGroup();
    if (ImGui::IsItemEdited() || (input && environment_snapshot(registry) != before)) {
        scene::mark_environment_changed(registry);
    }
}

} // namespace engine::editor
