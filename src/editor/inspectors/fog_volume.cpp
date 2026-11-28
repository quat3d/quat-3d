// Inspector section: Fog Volume (ROADMAP R13.3; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include <array>

#include "engine/scene/fog_volume.hpp"
#include "inspect.hpp"

namespace engine::editor {

namespace {

constexpr std::array<ui::EnumItem, 2> k_fog_volume_shapes{{
    {static_cast<int>(scene::FogVolumeShape::box), "Box", "The [-1, 1] cube scaled by the transform"},
    {static_cast<int>(scene::FogVolumeShape::ellipsoid), "Ellipsoid",
     "The unit sphere scaled by the transform"},
}};

} // namespace

template <>
struct ComponentInspector<scene::FogVolume> {
    static constexpr const char* title = "Fog Volume";
    static constexpr const char* codec = "fog_volume";
    static constexpr const char* icon = icon::cloud;
    static constexpr bool property_grid = true;
    static void draw(entt::registry&, entt::entity, scene::FogVolume& fog) {
        const scene::FogVolume defaults{};
        (void)ui::prop_enum("Shape", fog.shape, k_fog_volume_shapes, {.reset = defaults.shape});
        (void)ui::prop_float("Density", fog.density,
                             {.speed = 0.001F, .min = 0.0F, .max = 1.0F, .format = "%.4f /m"},
                             {.reset = defaults.density,
                              .tooltip = "Extinction inside; visibility is about 3.9 / density"});
        (void)ui::prop_color3("Albedo", fog.albedo, {.reset = defaults.albedo});
        (void)ui::prop_float("Edge fade", fog.edge_fade, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                             {.reset = defaults.edge_fade,
                              .tooltip = "Fraction of the half-extent over which the edges fade"});
        (void)ui::prop_float("Height falloff", fog.height_falloff,
                             {.speed = 0.05F, .min = 0.0F, .max = 20.0F},
                             {.reset = defaults.height_falloff,
                              .tooltip = "Density e-folds per unit of height from the bottom"});
    }
};

void register_fog_volume_inspector(InspectorRegistry& registry) {
    registry.add({.name = "fog_volume",
                  .order = 1550,
                  .icon = icon::cloud,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::FogVolume>(state, r, e, true);
        }});
}

} // namespace engine::editor
