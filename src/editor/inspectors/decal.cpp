// Inspector section: Decal (ROADMAP R24.1; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include <array>
#include <cstdint>
#include <string_view>

#include <glm/glm.hpp>

#include "engine/scene/decal.hpp"
#include "inspect.hpp"

namespace engine::editor {

namespace {

constexpr std::array<std::string_view, 4> k_texture_exts{".png", ".jpg", ".jpeg", ".ktx2"};

struct ChannelToggle {
    const char*   label;
    std::uint32_t bit;
    const char*   tooltip;
};
constexpr std::array<ChannelToggle, 5> k_channels{{
    {"Writes albedo", scene::decal_albedo, "Blend the tinted albedo over the surface's colour"},
    {"Writes normal", scene::decal_normal, "Bend the surface's normal with the normal map"},
    {"Writes roughness", scene::decal_roughness, "Blend the decal's roughness over the surface's"},
    {"Writes metallic", scene::decal_metallic, "Blend the decal's metalness over the surface's"},
    {"Emits light", scene::decal_emissive, "Add the decal's emissive radiance (texture-coloured) to the surface"},
}};

} // namespace

template <>
struct ComponentInspector<scene::Decal> {
    static constexpr const char* title = "Decal";
    static constexpr const char* codec = "decal";
    static constexpr const char* icon = icon::brush;
    static constexpr bool property_grid = true;
    static void draw(entt::registry&, entt::entity, scene::Decal& d,
                     const panels::InspectorState& state) {
        const scene::Decal defaults{};
        const ui::AssetSpec textures{.root = state.project_root, .extensions = k_texture_exts};
        ui::prop_note("Projects along the box's -Y; scale x / z = width / height, y = depth.");
        (void)ui::prop_asset("Albedo", d.albedo, textures,
                             {.tooltip = "Colour texture; its alpha is the decal's shape"});
        (void)ui::prop_asset("Normal map", d.normal_map, textures,
                             {.tooltip = "Tangent-space normal map (+Y up)"});
        (void)ui::prop_asset("ORM", d.orm, textures,
                             {.tooltip = "glTF packing: G roughness, B metallic"});
        glm::vec3 color(d.color);
        if (ui::prop_color3("Tint", color, {.reset = glm::vec3(defaults.color)})) {
            d.color = glm::vec4(color, d.color.a);
        }
        (void)ui::prop_float("Opacity", d.color.a, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                             {.reset = defaults.color.a});
        (void)ui::prop_float("Roughness", d.roughness, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                             {.reset = defaults.roughness,
                              .tooltip = "Factor on the ORM's G (the value without one)"});
        (void)ui::prop_float("Metallic", d.metallic, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                             {.reset = defaults.metallic,
                              .tooltip = "Factor on the ORM's B (the value without one)"});
        (void)ui::prop_float("Normal strength", d.normal_strength,
                             {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = defaults.normal_strength});
        (void)ui::prop_color3("Emissive (cd/m²)", d.emissive_nits,
                              {.reset = defaults.emissive_nits,
                               .tooltip = "Radiance of the emissive channel, shaped by the albedo's colour"},
                              /*hdr=*/true);
        ui::prop_separator("Channels");
        for (const ChannelToggle& c : k_channels) {
            bool on = (d.channels & c.bit) != 0U;
            if (ui::prop_bool(c.label, on, {.reset = (defaults.channels & c.bit) != 0U,
                                            .tooltip = c.tooltip})) {
                d.channels = on ? (d.channels | c.bit) : (d.channels & ~c.bit);
            }
        }
        ui::prop_separator("Fading");
        glm::vec2 angles(d.angle_fade_start, d.angle_fade_end);
        if (ui::prop_range("Angle fade", angles, {.speed = 0.5F, .min = 0.0F, .max = 90.0F,
                                                  .format = "%.1f deg"},
                           {.reset = glm::vec2(defaults.angle_fade_start, defaults.angle_fade_end),
                            .tooltip = "Full opacity below the first tilt, none past the second"})) {
            d.angle_fade_start = angles.x;
            d.angle_fade_end = angles.y;
        }
        (void)ui::prop_float("Edge fade", d.edge_fade, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                             {.reset = defaults.edge_fade,
                              .tooltip = "Fraction of the depth fading toward the box faces"});
        (void)ui::prop_int("Sort order", d.sort_order, {.min = -1000000, .max = 1000000},
                           {.reset = defaults.sort_order, .tooltip = "Higher draws on top"});
        (void)ui::prop_float("Fade distance", d.fade_distance,
                             {.speed = 0.5F, .min = 0.0F, .max = 100000.0F, .format = "%.1f m"},
                             {.reset = defaults.fade_distance,
                              .tooltip = "Not drawn beyond this camera distance (0 = always)"});
        (void)ui::prop_float("Fade length", d.fade_length,
                             {.speed = 0.1F, .min = 0.0F, .max = 100000.0F, .format = "%.1f m"},
                             {.reset = defaults.fade_length});
    }
};

void register_decal_inspector(InspectorRegistry& registry) {
    registry.add({.name = "decal",
                  .order = 1555,
                  .icon = icon::brush,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::Decal>(state, r, e, true);
        }});
}

} // namespace engine::editor
