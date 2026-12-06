#include "grass_inspector.hpp"

#include <cmath>
#include <cstdint>

#include <glm/glm.hpp>
#include <imgui.h>

#include "engine/scene/components.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

[[nodiscard]] float to_srgb(float c) {
    return c <= 0.0031308F ? c * 12.92F : 1.055F * std::pow(c, 1.0F / 2.4F) - 0.055F;
}

[[nodiscard]] float to_linear(float c) {
    return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F);
}

// The picker shows sRGB (what artists pick); the component stores linear.
void color_srgb(const char* label, glm::vec3& linear, const glm::vec3& default_linear,
                const char* tooltip = nullptr) {
    glm::vec3 srgb(to_srgb(linear.r), to_srgb(linear.g), to_srgb(linear.b));
    const glm::vec3 default_srgb(to_srgb(default_linear.r), to_srgb(default_linear.g),
                                 to_srgb(default_linear.b));
    if (ui::prop_color3(label, srgb, {.reset = default_srgb, .tooltip = tooltip})) {
        linear = glm::vec3(to_linear(srgb.r), to_linear(srgb.g), to_linear(srgb.b));
    }
}

// 0..1 slider with a reset arrow.
void unit_slider(const char* label, float& v, float def, const char* tooltip = nullptr,
                 float max = 1.0F, const char* format = "%.2f") {
    (void)ui::prop_float(label, v,
                         {.speed = 0.01F, .min = 0.0F, .max = max, .format = format, .slider = true,
                          .clamp = true},
                         {.reset = def, .tooltip = tooltip});
}

} // namespace

// Draws the Grass component's fields as property-grid rows: the caller opens
// the grid (inspectors/grass.cpp sets property_grid).
void draw_grass(scene::Grass& grass) {
    renderer::GrassSettings& g = grass.settings;
    const renderer::GrassSettings d{};

    int seed = static_cast<int>(g.seed & 0x7FFFFFFFU);
    if (ui::prop_int("Seed", seed, {.speed = 1.0F, .min = 0, .max = 0x7FFFFFFF},
                     {.reset = static_cast<int>(d.seed & 0x7FFFFFFFU),
                      .tooltip = "The same seed grows the same blades"})) {
        g.seed = static_cast<std::uint32_t>(seed);
    }
    (void)ui::prop_float("Density", g.density,
                         {.speed = 0.5F, .min = 0.0F, .max = 1000.0F, .format = "%.1f / m\u00b2"},
                         {.reset = d.density,
                          .tooltip = "Blades per square metre; cost grows with density x radius\u00b2"});
    (void)ui::prop_float("Radius", g.radius,
                         {.speed = 0.5F, .min = 0.0F, .max = 500.0F, .format = "%.1f m"},
                         {.reset = d.radius, .tooltip = "Grass grows within this distance of the camera"});
    (void)ui::prop_range("Blade height", g.height_range,
                         {.speed = 0.01F, .min = 0.01F, .max = 5.0F, .format = "%.2f m"},
                         {.reset = d.height_range});
    (void)ui::prop_range("Blade width", g.width_range,
                         {.speed = 0.001F, .min = 0.001F, .max = 0.5F, .format = "%.3f m"},
                         {.reset = d.width_range});
    color_srgb("Base colour", g.base_color, d.base_color);
    color_srgb("Tip colour", g.tip_color, d.tip_color);

    ui::prop_separator("Look");
    (void)ui::prop_float("Clump size", g.clump_size,
                         {.speed = 0.01F, .min = 0.0F, .max = 8.0F, .format = "%.2f m", .slider = true,
                          .clamp = true},
                         {.reset = d.clump_size,
                          .tooltip = "Blades grow in tufts this far apart (0: an even carpet)"});
    unit_slider("Clump strength", g.clump_strength, d.clump_strength,
                "How far each blade moves toward its tuft's centre", 0.9F);
    unit_slider("Colour variation", g.color_variation, d.color_variation);
    color_srgb("Dry colour", g.dry_color, d.dry_color);
    unit_slider("Dry fraction", g.dry_fraction, d.dry_fraction, "Share of tufts that are dry");
    unit_slider("Root tint", g.root_tint, d.root_tint,
                "Blade bases take the colour of the ground they grow from");
    unit_slider("Translucency", g.translucency, d.translucency,
                "Light let through the blades: grass lit from behind glows");
    (void)ui::prop_bool("Receive decals", g.receive_decals,
                        {.reset = d.receive_decals,
                         .tooltip = "Decals paint the blades in their box too; off: only the ground"});
    color_srgb("Ground cover colour", g.ground_cover_color, d.ground_cover_color);
    unit_slider("Ground cover", g.ground_cover, d.ground_cover,
                "Tints the ground between tufts toward the cover colour");
    unit_slider("Far ground cover", g.far_ground_cover, d.far_ground_cover,
                "Tints the ground toward the blades' colour where they thin out");

    ui::prop_separator("Wind");
    unit_slider("Strength", g.wind_strength, d.wind_strength, nullptr, 2.0F);
    float heading = glm::degrees(std::atan2(g.wind_direction.y, g.wind_direction.x));
    const float default_heading = glm::degrees(std::atan2(d.wind_direction.y, d.wind_direction.x));
    if (ui::prop_float("Direction", heading,
                       {.speed = 1.0F, .min = -180.0F, .max = 180.0F, .format = "%.0f\u00b0",
                        .slider = true, .clamp = true},
                       {.reset = default_heading, .tooltip = "Ignored while the scene has a weather"})) {
        const float h = glm::radians(heading);
        g.wind_direction = glm::vec2(std::cos(h), std::sin(h));
    }
    unit_slider("Frequency", g.wind_frequency, d.wind_frequency, nullptr, 3.0F, "%.2f Hz");

    ui::prop_separator("Where it grows");
    (void)ui::prop_range("Slope", g.slope_deg,
                         {.speed = 0.5F, .min = 0.0F, .max = 90.0F, .format = "%.0f\u00b0"},
                         {.reset = d.slope_deg});
    (void)ui::prop_range("Height", g.height_m,
                         {.speed = 1.0F, .min = -100000.0F, .max = 100000.0F, .format = "%.0f m"},
                         {.reset = d.height_m});
    (void)ui::prop_bool("Terrain only", g.terrain_only, {.reset = d.terrain_only});
    if (!g.terrain_only) {
        (void)ui::prop_float("Ground Y", g.ground_y,
                             {.speed = 0.05F, .min = -100000.0F, .max = 100000.0F, .format = "%.2f m"},
                             {.reset = d.ground_y, .tooltip = "Flat ground height where no terrain is loaded"});
    }

    ui::prop_separator("Seasons");
    glm::vec4 dryness(g.season_dryness[0], g.season_dryness[1], g.season_dryness[2], g.season_dryness[3]);
    const glm::vec4 default_dryness(d.season_dryness[0], d.season_dryness[1], d.season_dryness[2],
                                    d.season_dryness[3]);
    if (ui::prop_vec4("Dryness", dryness, {.speed = 0.01F, .min = 0.0F, .max = 1.0F, .format = "%.2f"},
                      {.reset = default_dryness,
                       .tooltip = "How far the field dries toward the dry colour at mid-spring, summer, "
                                  "autumn and winter"})) {
        for (int i = 0; i < 4; ++i) g.season_dryness[static_cast<std::size_t>(i)] = glm::clamp(dryness[i], 0.0F, 1.0F);
    }
    unit_slider("Spring freshness", g.spring_freshness, d.spring_freshness,
                "How much lighter and fresher the green of spring growth is");

    ui::prop_separator("Level of detail");
    unit_slider("LOD start", g.lod_start, d.lod_start,
                "Distance (fraction of the radius) where blades start thinning out and lose segments");
    unit_slider("Far density", g.far_density, d.far_density, "Fraction of blades kept at the radius");
    (void)ui::prop_float("Min blade width", g.min_blade_px,
                         {.speed = 0.05F, .min = 0.0F, .max = 8.0F, .format = "%.1f px", .slider = true,
                          .clamp = true},
                         {.reset = d.min_blade_px,
                          .tooltip = "Thinner blades thin out and the rest widen (0: off)"});
}

} // namespace engine::editor
