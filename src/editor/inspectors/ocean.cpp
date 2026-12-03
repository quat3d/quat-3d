// Inspector section: Ocean (ROADMAP R16.1; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include "engine/scene/ocean.hpp"
#include "inspect.hpp"

namespace engine::editor {

template <>
struct ComponentInspector<scene::Ocean> {
    static constexpr const char* title = "Ocean";
    static constexpr const char* codec = "ocean";
    static constexpr const char* icon = icon::waves;
    static constexpr bool property_grid = true;
    static bool* enabled(scene::Ocean& o) { return &o.enabled; }
    static void draw(entt::registry&, entt::entity, scene::Ocean& o) {
        const scene::Ocean d{};
        (void)ui::prop_bool("Wind from weather", o.wind_from_weather,
                            {.reset = d.wind_from_weather,
                             .tooltip = "Take wind speed and heading from the scene's weather"});
        if (!o.wind_from_weather) {
            (void)ui::prop_float("Wind speed", o.wind_speed,
                                 {.speed = 0.1F, .min = 0.0F, .max = 40.0F, .format = "%.1f m/s"},
                                 {.reset = d.wind_speed, .tooltip = "Mean wind 10 m above the sea"});
            (void)ui::prop_float("Wind heading", o.wind_dir_deg,
                                 {.speed = 0.5F, .min = -360.0F, .max = 360.0F, .format = "%.1f°"},
                                 {.reset = d.wind_dir_deg,
                                  .tooltip = "Direction the wind blows toward (+X toward +Z)"});
        }
        (void)ui::prop_float("Fetch", o.fetch_km,
                             {.speed = 1.0F, .min = 0.1F, .max = 2000.0F, .format = "%.0f km"},
                             {.reset = d.fetch_km, .tooltip = "Open water the wind has blown over"});
        (void)ui::prop_float("Depth", o.depth_m,
                             {.speed = 1.0F, .min = 0.5F, .max = 10000.0F, .format = "%.1f m"},
                             {.reset = d.depth_m, .tooltip = "Shallow water damps long waves"});
        (void)ui::prop_float("Peak enhancement", o.peak_enhancement,
                             {.speed = 0.05F, .min = 1.0F, .max = 7.0F, .format = "%.2f"},
                             {.reset = d.peak_enhancement, .tooltip = "JONSWAP gamma"});
        (void)ui::prop_float("Swell", o.swell, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                             {.reset = d.swell, .tooltip = "0 a wind sea, 1 long-crested swell"});
        (void)ui::prop_float("Amplitude", o.amplitude, {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = d.amplitude, .tooltip = "Multiplier on the wave height"});
        (void)ui::prop_float("Choppiness", o.choppiness, {.speed = 0.01F, .min = 0.0F, .max = 2.0F},
                             {.reset = d.choppiness, .tooltip = "Horizontal displacement: sharper crests"});
        (void)ui::prop_u32("Seed", o.seed, {.min = 0, .max = 0x7FFFFFFF}, {.reset = d.seed});
        (void)ui::prop_color3("Absorption", o.absorption,
                              {.reset = d.absorption, .tooltip = "Per metre of water, per channel"},
                              true);
        (void)ui::prop_color3("Scattering", o.scattering,
                              {.reset = d.scattering, .tooltip = "In-water scattering per metre"}, true);
        (void)ui::prop_float("Subsurface", o.subsurface, {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = d.subsurface, .tooltip = "Light through thin wave crests"});
        (void)ui::prop_float("Foam", o.foam, {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = d.foam, .tooltip = "Whitecap coverage multiplier"});
        (void)ui::prop_float("Foam decay", o.foam_decay_s,
                             {.speed = 0.05F, .min = 0.05F, .max = 30.0F, .format = "%.2f s"},
                             {.reset = d.foam_decay_s, .tooltip = "Time a whitecap takes to fade to 1/e"});
        (void)ui::prop_float("Hull foam", o.wake_foam, {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = d.wake_foam, .tooltip = "White water floating hulls leave (0 = none)"});
        (void)ui::prop_float("Roughness", o.roughness, {.speed = 0.001F, .min = 0.0F, .max = 0.5F},
                             {.reset = d.roughness, .tooltip = "Slope roughness below the finest cascade"});
        (void)ui::prop_float("Water density", o.density_kg_m3,
                             {.speed = 1.0F, .min = 1.0F, .max = 5000.0F, .format = "%.0f kg/m³"},
                             {.reset = d.density_kg_m3, .tooltip = "Buoyancy: 1025 sea water, 1000 fresh"});
        (void)ui::prop_int("Physics cascades", o.physics_cascades, {.min = 1, .max = 3},
                           {.reset = d.physics_cascades,
                            .tooltip = "Wave cascades buoyancy samples (the shortest are left out)"});
        ui::prop_note("Resolution and cascade sizes are edited in the scene file or with ocean.set.");
    }
};

void register_ocean_inspector(InspectorRegistry& registry) {
    registry.add({.name = "ocean",
                  .order = 1560,
                  .icon = icon::waves,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::Ocean>(state, r, e, true);
        }});
}

} // namespace engine::editor
