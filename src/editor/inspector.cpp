#include "inspector.hpp"

#include "asset_import_panel.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include <imgui.h>

#include "engine/core/log.hpp"
#include "engine/scene/scene.hpp"
#include "inspectors/inspect.hpp"
#include "panels/inspector_parts.hpp"
#include "shell/panels.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

void InspectorRegistry::add(InspectorEntry entry) {
    const auto clash = [&](std::string why) {
        violations_.push_back("inspector section '" + std::string(entry.name) + "': " + std::move(why));
    };
    for (const InspectorEntry& e : entries_) {
        if (e.name == entry.name) clash("added twice");
        const bool before_dep = std::ranges::find(entry.after, e.name) != entry.after.end();
        if (before_dep && e.order >= entry.order) {
            clash("order " + std::to_string(entry.order) + " must be greater than '" +
                  std::string(e.name) + "' (" + std::to_string(e.order) + "), which it lists in `after`");
        }
        const bool after_user = std::ranges::find(e.after, entry.name) != e.after.end();
        if (after_user && e.order <= entry.order) {
            clash("order " + std::to_string(entry.order) + " must be less than '" +
                  std::string(e.name) + "' (" + std::to_string(e.order) + "), which lists it in `after`");
        }
    }
    const auto at = std::ranges::upper_bound(entries_, entry.order, {},
                                             [](const InspectorEntry& e) { return e.order; });
    entries_.insert(at, std::move(entry));
}

const char* InspectorRegistry::icon_for(std::string_view codec) const {
    for (const InspectorEntry& e : entries_) {
        if (e.name == codec && e.icon != nullptr) return e.icon;
    }
    return nullptr;
}

const InspectorRegistry& inspector_registry() {
    static const InspectorRegistry registry = [] {
        InspectorRegistry r;
        register_engine_inspectors(r);
        // A contradiction is a build defect the InspectorSections tests catch.
        for (const std::string& v : r.violations()) core::log(core::LogLevel::error, "editor", "{}", v);
        return r;
    }();
    return registry;
}

void draw_inspector(scene::Scene& scene, entt::entity selected, panels::InspectorState& state,
                    bool* open) {
    if (open != nullptr && !*open) return;
    if (!ImGui::Begin(shell::panel_window_name(shell::Panel::inspector).c_str(), open)) {
        ImGui::End();
        return;
    }
    entt::registry& r = scene.registry();
    // The asset selected in the Assets panel: its Import section leads (E2.5).
    bool drew_import = false;
    if (state.asset_selected != nullptr && !state.asset_selected->empty() && state.asset_ops != nullptr &&
        state.asset_import != nullptr) {
        drew_import = draw_asset_import(*state.asset_ops, *state.asset_import, *state.asset_selected);
        if (drew_import) ImGui::Separator();
    }
    if (selected == entt::null || !r.valid(selected)) {
        if (!drew_import) {
            (void)ui::empty_state(icon::mouse_pointer_2, "Nothing selected",
                                  "Select an entity in the Hierarchy or click it in the viewport.");
        }
        ImGui::End();
        return;
    }

    panels::entity_header(scene, selected);
    // One section per component (src/editor/inspectors/), in their order.
    for (const InspectorEntry& entry : inspector_registry().entries()) {
        if (!entry.draw) continue; // an icon-only entry
        entry.draw(state, r, selected);
    }

    panels::add_component_button(r, selected, state);
    ImGui::End();
}

} // namespace engine::editor
