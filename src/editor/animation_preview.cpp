#include "animation_preview.hpp"

#include <algorithm>
#include <cstdio>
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

    if (ui::section_header("Playback")) {
        const bool playing = animator->speed != 0.0F;
        if (ui::button(playing ? "Pause" : "Play", ui::ButtonKind::primary, ImVec2(-1.0F, 0.0F))) {
            if (playing) {
                state.resume_speed = animator->speed;
                animator->speed = 0.0F;
            } else {
                animator->speed = state.resume_speed != 0.0F ? state.resume_speed : 1.0F;
            }
        }
        if (ui::begin_property_grid("animation-playback")) {
            const float end = std::max(duration, 0.001F);
            (void)ui::prop_float("Time", animator->time,
                                 {.speed = 0.01F, .min = 0.0F, .max = end, .format = "%.2f s",
                                  .slider = true, .clamp = true},
                                 {.tooltip = "Playback position in the clip"});
            (void)ui::prop_float("Speed", animator->speed,
                                 {.speed = 0.01F, .min = -3.0F, .max = 3.0F, .format = "%.2fx",
                                  .slider = true},
                                 {.reset = 1.0F, .tooltip = "Negative plays backwards; 0 pauses"});
            (void)ui::prop_bool("Loop", animator->looping,
                                {.reset = true, .tooltip = "Wrap around at the end of the clip"});
            if (overlays != nullptr) { // the renderer's skeleton overlay (#277), every skin
                (void)ui::prop_bool("Show joints", overlays->joints,
                                    {.reset = false, .tooltip = "Skeleton overlay in the viewport"});
            }
            char length[32];
            std::snprintf(length, sizeof length, "%.2f s", static_cast<double>(duration));
            ui::prop_value("Clip length", length);
            ui::end_property_grid();
        }
    }

    ImGui::End();
}

} // namespace engine::editor
