// Inspector section: Simulation (ROADMAP G21.0; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include <cstdint>

#include "inspect.hpp"
#include "engine/scene/sim_session.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::SimWorldSettings> {
    static constexpr const char* title = "Simulation";
    static constexpr const char* codec = "sim_world";
    static constexpr const char* icon = icon::timer;
    static constexpr bool property_grid = true;
    static void draw(entt::registry&, entt::entity, scene::SimWorldSettings& s) {
        // The seed is edited as its low 31 bits here; scene files and the
        // remote API take the full range.
        int seed = static_cast<int>(s.seed & 0x7FFFFFFFU);
        if (ui::prop_int("Seed", seed, {.speed = 1.0F, .min = 0, .max = 0x7FFFFFFF})) {
            s.seed = static_cast<std::uint64_t>(seed);
        }
        (void)ui::prop_u32("Tick rate (Hz)", s.tick_hz, {.speed = 1.0F, .min = 1, .max = 1000});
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
