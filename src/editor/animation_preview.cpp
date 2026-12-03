#include "animation_preview.hpp"

#include <algorithm>
#include <vector>

#include <imgui.h>

#include "engine/scene/components.hpp"
#include "engine/scene/debug_lines.hpp"
#include "engine/scene/scene.hpp"
#include "shell/panels.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

void draw_animation_preview(scene::Scene& scene, entt::entity selected,
                            AnimationPreviewState& state, scene::DebugOverlays* overlays) {
    if (!ImGui::Begin(shell::panel_window_name(shell::Panel::animation).c_str())) {
        ImGui::End();
        return;
    }
    entt::registry& r = scene.registry();
    // The Animator playing the selection: its own, else its model root's (a
    // skinned part or a bone of an animated model).
    entt::entity owner = entt::null;
    for (std::size_t guard = 0; selected != entt::null && r.valid(selected) && guard < 4096;
         ++guard) {
        if (r.all_of<scene::Animator>(selected)) {
            owner = selected;
            break;
        }
        const auto* p = r.try_get<scene::Parent>(selected);
        selected = p != nullptr ? p->entity : entt::null;
    }
    auto* animator = owner != entt::null ? r.try_get<scene::Animator>(owner) : nullptr;
    if (animator == nullptr) {
        (void)ui::empty_state(icon::clapperboard, "No animation",
                              "Select an entity with an Animator (an animated glTF) to scrub "
                              "its clip.");
        ImGui::End();
        return;
    }

    const float duration =
        (animator->clip.valid() && animator->clip.is_loaded()) ? animator->clip->duration : 0.0F;

    const bool playing = animator->speed != 0.0F;
    if (ImGui::Button(playing ? "Pause" : "Play")) {
        if (playing) {
            state.resume_speed = animator->speed;
            animator->speed = 0.0F;
        } else {
            animator->speed = state.resume_speed != 0.0F ? state.resume_speed : 1.0F;
        }
    }
    ImGui::SameLine();
    ImGui::Checkbox("loop", &animator->looping);
    if (overlays != nullptr) { // the renderer's skeleton overlay (#277), every skin
        ImGui::SameLine();
        ImGui::Checkbox("joints", &overlays->joints);
    }

    float time = animator->time;
    if (ImGui::SliderFloat("time", &time, 0.0F, std::max(duration, 0.001F), "%.2fs")) {
        animator->time = time;
    }
    float speed = animator->speed;
    if (ImGui::SliderFloat("speed", &speed, -3.0F, 3.0F, "%.2fx")) {
        animator->speed = speed;
    }
    ImGui::Text("clip duration: %.2fs", duration);

    ImGui::End();
}

} // namespace engine::editor
