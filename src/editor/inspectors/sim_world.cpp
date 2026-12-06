// Inspector section: Simulation (ROADMAP G21.0, G21.0b; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include <cstdint>

#include "inspect.hpp"
#include "engine/scene/rts_map_job.hpp"
#include "engine/scene/sim_session.hpp"

namespace engine::editor {

namespace {

// The map's bake and check, without blocking the frame (#611): buttons, a
// progress bar while a job runs, a Cancel, and a badge for the last result.
// The state is scene::rts_map_panel_view; the application starts the jobs.
void draw_map_section(entt::registry& registry, scene::SimWorldSettings& s) {
    (void)ui::prop_text("Map", s.map,
                        {.reset = std::string{}, .tooltip = "The baked movement map (*.rtsmap), project-relative, e.g. maps/skirmish.rtsmap"},
                        true);
    const scene::RtsMapPanelView view = scene::rts_map_panel_view(registry, s.map);
    ImGui::BeginDisabled(!view.can_start);
    if (ImGui::Button("Bake map")) scene::rts_map_panel_request(registry, scene::RtsMapJobKind::bake, s.map, false);
    ImGui::SameLine();
    if (ImGui::Button("Check")) scene::rts_map_panel_request(registry, scene::RtsMapJobKind::check, s.map, false);
    ImGui::EndDisabled();
    if (view.running) {
        ImGui::SameLine();
        ImGui::BeginDisabled(!view.can_cancel);
        if (ImGui::Button("Cancel")) scene::rts_map_panel_cancel(registry);
        ImGui::EndDisabled();
        ImGui::ProgressBar(view.progress, ImVec2(-1.0F, 0.0F), view.status.c_str());
    }
    if (!view.has_path) {
        ui::prop_note("Set a map path (ending in .rtsmap) to bake it from the terrain and static colliders.");
        return;
    }
    switch (view.badge) {
    case scene::RtsMapBadge::up_to_date: ui::prop_value("Map status", "Up to date"); break;
    case scene::RtsMapBadge::stale:
        ui::prop_value("Map status", "Stale: bake again", view.message.empty() ? nullptr : view.message.c_str());
        break;
    case scene::RtsMapBadge::failed:
        ui::prop_value("Map status", "Failed", view.message.empty() ? nullptr : view.message.c_str());
        break;
    case scene::RtsMapBadge::unknown: ui::prop_value("Map status", "Not checked"); break;
    }
}

} // namespace

template <>
struct ComponentInspector<scene::SimWorldSettings> {
    static constexpr const char* title = "Simulation";
    static constexpr const char* codec = "sim_world";
    static constexpr const char* icon = icon::timer;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& registry, entt::entity, scene::SimWorldSettings& s) {
        // The seed is edited as its low 31 bits here; scene files and the
        // remote API take the full range.
        int seed = static_cast<int>(s.seed & 0x7FFFFFFFU);
        if (ui::prop_int("Seed", seed, {.speed = 1.0F, .min = 0, .max = 0x7FFFFFFF})) {
            s.seed = static_cast<std::uint64_t>(seed);
        }
        (void)ui::prop_u32("Tick rate (Hz)", s.tick_hz, {.speed = 1.0F, .min = 1, .max = 1000});
        draw_map_section(registry, s);
        ui::prop_note("Play runs the scene's deterministic simulation at this fixed rate; sim.* and units.* "
                      "(remote, MCP and Lua) drive and inspect it.");
    }
};

void register_sim_world_inspector(InspectorRegistry& registry) {
    registry.add({.name = "sim_world",
                  .order = 2950,
                  .icon = icon::timer,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::SimWorldSettings>(state, r, e, true);
        }});
}

} // namespace engine::editor
