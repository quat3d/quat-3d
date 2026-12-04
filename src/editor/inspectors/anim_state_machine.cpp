// Inspector section: Animation State Machine (ROADMAP A14.3, #336; one file
// per component, ROADMAP S9). Registered by the generated inspectors.cpp;
// see inspectors/inspect.hpp.
//
// Edits what is tuned by hand — each state's clip, speed and looping, the
// parameters' values — and shows the transitions and where the machine is.
// Adding states and transitions is structural authoring: scene JSON, the
// remote `scene.update` / MCP `scene_update`, or Lua.

#include <cstdio>
#include <string>
#include <vector>

#include "engine/scene/anim_state_machine.hpp"
#include "inspect.hpp"

namespace engine::editor {

namespace {

[[nodiscard]] std::string transition_text(const scene::AnimSmTransition& t) {
    std::string out = (t.from.empty() ? std::string("any") : t.from) + " -> " + t.to;
    for (std::size_t i = 0; i < t.conditions.size(); ++i) {
        const scene::AnimSmCondition& c = t.conditions[i];
        char value[32];
        std::snprintf(value, sizeof(value), "%g", static_cast<double>(c.value));
        out += (i == 0 ? " when " : " and ") + c.parameter + " " +
               std::string(scene::anim_compare_symbol(c.op)) + " " + value;
    }
    if (t.exit_time) {
        char exit[48];
        std::snprintf(exit, sizeof(exit), " after %g of the clip", static_cast<double>(*t.exit_time));
        out += exit;
    }
    return out;
}

} // namespace

template <>
struct ComponentInspector<scene::AnimStateMachineComponent> {
    static constexpr const char* title = "Animation State Machine";
    static constexpr const char* codec = "anim_state_machine";
    static constexpr const char* icon = icon::workflow;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& r, entt::entity e, scene::AnimStateMachineComponent& sm) {
        const scene::Animator* animator = r.try_get<scene::Animator>(e);
        if (animator == nullptr) {
            ui::prop_note("Needs an animator: put the state machine on a glTF model's root.");
        }
        ui::prop_value("Current", sm.current.empty() ? "(starts in play)" : sm.current);
        if (!sm.current.empty()) {
            char time[32];
            std::snprintf(time, sizeof(time), "%.2f s", static_cast<double>(sm.state_time));
            ui::prop_value("Time in state", time);
        }

        ui::prop_separator("Parameters");
        if (sm.parameters.empty()) ui::prop_note("No parameters: transitions without conditions only.");
        for (scene::AnimSmParameter& p : sm.parameters) {
            (void)ui::prop_float(p.name.c_str(), p.value, {.speed = 0.01F});
        }

        ui::prop_separator("States");
        std::vector<std::string> clips;
        if (animator != nullptr) {
            for (std::size_t i = 0; i < animator->clips.size(); ++i) {
                clips.push_back(scene::animator_clip_name(*animator, i));
            }
        }
        for (std::size_t i = 0; i < sm.states.size(); ++i) {
            scene::AnimSmState& s = sm.states[i];
            ImGui::PushID(static_cast<int>(i));
            const bool initial = sm.initial.empty() ? i == 0 : sm.initial == s.name;
            ui::prop_separator((s.name + (initial ? "  (initial)" : "")).c_str());
            if (!clips.empty()) {
                std::vector<ui::EnumItem> items;
                int selected = -1;
                for (std::size_t c = 0; c < clips.size(); ++c) {
                    items.push_back({static_cast<int>(c), clips[c].c_str(), nullptr});
                    if (clips[c] == s.clip) selected = static_cast<int>(c);
                }
                if (ui::prop_enum("Clip", selected, items) && selected >= 0) {
                    s.clip = clips[static_cast<std::size_t>(selected)];
                    scene::state_edited(sm, s.name);
                }
            } else {
                ui::prop_value("Clip", s.clip);
            }
            // An edit to the running state reaches the Animator at once.
            if (ui::prop_float("Speed", s.speed, {.speed = 0.01F, .min = -10.0F, .max = 10.0F})) {
                scene::state_edited(sm, s.name);
            }
            if (ui::prop_bool("Looping", s.looping)) scene::state_edited(sm, s.name);
            ImGui::PopID();
        }

        ui::prop_separator("Transitions");
        if (sm.transitions.empty()) ui::prop_note("No transitions.");
        for (const scene::AnimSmTransition& t : sm.transitions) {
            ui::prop_note(transition_text(t).c_str());
        }
        ui::prop_note("Add states and transitions in the scene JSON, over MCP (scene_update) or "
                      "from Lua; scripts set parameters with e:set_anim_param.");
    }
};

void register_anim_state_machine_inspector(InspectorRegistry& registry) {
    registry.add({.name = "anim_state_machine",
                  .order = 1075,
                  .after = {"animator"},
                  .icon = icon::workflow,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::AnimStateMachineComponent>(state, r, e, true);
        }});
}

} // namespace engine::editor
