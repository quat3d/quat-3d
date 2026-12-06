// Inspector section: Biome (ROADMAP R14.4; S9: one file per component).
// Registered by the generated inspectors.cpp; see inspectors/inspect.hpp.

#include <cstdio>
#include <string_view>

#include "engine/scene/biome.hpp"
#include "engine/scene/biome_models.hpp"
#include "engine/scene/biome_place.hpp"
#include "inspect.hpp"

namespace engine::editor {

namespace {

// A range rule: an on/off row, then its [min, max] and soft band when on.
void draw_range_rule(const char* label, scene::BiomeRange& rule, const ui::DragSpec& spec,
                     float max_soft, const char* tooltip) {
    ImGui::PushID(label);
    (void)ui::prop_bool(label, rule.enabled, {.reset = false, .tooltip = tooltip});
    if (rule.enabled) {
        glm::vec2 range(rule.min, rule.max);
        if (ui::prop_range("  Range", range, spec)) {
            rule.min = range.x;
            rule.max = range.y;
        }
        (void)ui::prop_float("  Soft", rule.soft,
                             {.speed = spec.speed, .min = 0.0F, .max = max_soft, .format = spec.format},
                             {.reset = 0.0F, .tooltip = "Width over which the weight falls to 0 past either end"});
    }
    ImGui::PopID();
}

void draw_recipe(scene::BiomeRecipe& r, const ui::AssetSpec& models, const scene::BiomeRecipeModel* model) {
    const scene::BiomeRecipe defaults{};
    (void)ui::prop_text("Name", r.name,
                        {.tooltip = "Keys the recipe's random stream (unique): renaming moves its placements; unnamed, it is keyed by its position"}, true);
    (void)ui::prop_bool("Enabled", r.enabled, {.reset = true});
    (void)ui::prop_asset("Model", r.gltf_path, models, {.tooltip = "glTF relative to the project root"});
    (void)ui::prop_text("Node", r.gltf_node, {.tooltip = "Only this node's subtree (empty = all)"}, true);
    if (model != nullptr && model->resolved == scene::biome_model_source_hash(r) && !model->error.empty()) {
        ui::prop_note(("Model: " + model->error).c_str());
    }
    (void)ui::prop_float("Density", r.density,
                         {.speed = 0.001F, .min = 0.0F, .max = scene::k_max_biome_density, .format = "%.4f /m²"},
                         {.reset = defaults.density, .tooltip = "Placements per square metre where every rule is met"});
    (void)ui::prop_float("Range", r.range_m,
                         {.speed = 1.0F, .min = 0.0F, .max = scene::k_max_biome_range_m, .format = "%.0f m"},
                         {.reset = defaults.range_m,
                          .tooltip = "Placed within this distance of the camera (0: never placed at runtime)"});
    (void)ui::prop_float("Min spacing", r.min_spacing,
                         {.speed = 0.05F, .min = 0.0F, .max = 1000.0F, .format = "%.2f m"},
                         {.reset = 0.0F, .tooltip = "No two placements of this recipe closer (up to the cell size)"});

    int priority = r.priority;
    if (ui::prop_int("Priority", priority, {.speed = 0.1F, .min = -1000, .max = 1000},
                     {.reset = 0, .tooltip = "Higher-priority recipes clear lower ones within their clearance"})) {
        r.priority = priority;
    }
    (void)ui::prop_float("Clearance", r.clearance_m,
                         {.speed = 0.05F, .min = 0.0F, .max = 1000.0F, .format = "%.2f m"},
                         {.reset = 0.0F,
                          .tooltip = "Lower-priority recipes place nothing this close (canopy radius; at most 3 cells)"});
    if (r.clearance_m > scene::biome_clearance(r) && r.enabled && r.density > 0.0F) {
        ui::prop_note("Clearance is capped at 3 cells of this recipe at its density.");
    }

    ui::prop_separator("Rules");
    draw_range_rule("Height", r.height, {.speed = 1.0F, .min = -100000.0F, .max = 100000.0F, .format = "%.0f m"},
                    10000.0F, "Ground height range");
    draw_range_rule("Slope", r.slope, {.speed = 0.5F, .min = 0.0F, .max = 90.0F, .format = "%.1f°"}, 90.0F,
                    "Ground slope range in degrees");
    (void)ui::prop_bool("Aspect", r.aspect.enabled,
                        {.reset = false, .tooltip = "Prefer slopes facing one compass direction"});
    if (r.aspect.enabled) {
        (void)ui::prop_float("  Facing", r.aspect.facing_deg,
                             {.speed = 1.0F, .min = -360.0F, .max = 360.0F, .format = "%.0f°"},
                             {.reset = defaults.aspect.facing_deg,
                              .tooltip = "Preferred downhill direction (0 = +Z, 90 = +X)"});
        (void)ui::prop_float("  Min alignment", r.aspect.min_alignment,
                             {.speed = 0.01F, .min = -1.0F, .max = 1.0F, .format = "%.2f"},
                             {.reset = defaults.aspect.min_alignment,
                              .tooltip = "Cosine between downhill and facing for full weight"});
        (void)ui::prop_float("  Soft", r.aspect.soft, {.speed = 0.01F, .min = 0.0F, .max = 2.0F},
                             {.reset = defaults.aspect.soft});
        (void)ui::prop_float("  Flat below", r.aspect.flat_deg,
                             {.speed = 0.1F, .min = 0.0F, .max = 45.0F, .format = "%.1f°"},
                             {.reset = defaults.aspect.flat_deg,
                              .tooltip = "Slopes gentler than this ignore the aspect rule"});
    }
    (void)ui::prop_bool("Tree line", r.tree_line.enabled,
                        {.reset = false, .tooltip = "Thin out toward an altitude, higher on warm slopes"});
    if (r.tree_line.enabled) {
        (void)ui::prop_float("  Altitude", r.tree_line.altitude_m,
                             {.speed = 1.0F, .min = -100000.0F, .max = 100000.0F, .format = "%.0f m"},
                             {.reset = defaults.tree_line.altitude_m});
        (void)ui::prop_float("  Falloff", r.tree_line.falloff_m,
                             {.speed = 1.0F, .min = 0.0F, .max = 10000.0F, .format = "%.0f m"},
                             {.reset = defaults.tree_line.falloff_m,
                              .tooltip = "Height below the line over which the weight falls to 0"});
        (void)ui::prop_float("  Warm facing", r.tree_line.warm_deg,
                             {.speed = 1.0F, .min = -360.0F, .max = 360.0F, .format = "%.0f°"},
                             {.reset = defaults.tree_line.warm_deg});
        (void)ui::prop_float("  Warm shift", r.tree_line.aspect_shift_m,
                             {.speed = 1.0F, .min = -10000.0F, .max = 10000.0F, .format = "%.0f m"},
                             {.reset = 0.0F,
                              .tooltip = "How much higher the line sits on steep warm-facing slopes"});
    }
    constexpr ui::DragSpec unit_spec{.speed = 0.01F, .min = 0.0F, .max = 1.0F, .format = "%.2f"};
    draw_range_rule("Flow", r.flow, unit_spec, 1.0F, "Erosion flow / moisture (vista tiles only)");
    draw_range_rule("Deposition", r.deposition, unit_spec, 1.0F, "Sediment deposition (vista tiles only)");
    draw_range_rule("Wear", r.wear, unit_spec, 1.0F, "Erosion wear (vista tiles only)");
    draw_range_rule("Curvature", r.curvature, unit_spec, 1.0F, "Ground curvature (vista tiles only)");
    (void)ui::prop_float("Clustering", r.cluster.strength, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                         {.reset = 0.0F, .tooltip = "How strongly a noise gathers placements into patches"});
    if (r.cluster.strength > 0.0F) {
        (void)ui::prop_float("  Patch size", r.cluster.scale_m,
                             {.speed = 0.5F, .min = 0.01F, .max = 100000.0F, .format = "%.1f m"},
                             {.reset = defaults.cluster.scale_m});
    }

    ui::prop_separator("Look");
    (void)ui::prop_range("Scale", r.scale_range, {.speed = 0.01F, .min = 0.001F, .max = 1000.0F},
                         {.reset = defaults.scale_range});
    (void)ui::prop_bool("Random yaw", r.random_yaw, {.reset = true});
    (void)ui::prop_float("Align to ground", r.align_to_normal, {.speed = 0.01F, .min = 0.0F, .max = 1.0F},
                         {.reset = 0.0F, .tooltip = "0 upright, 1 along the ground normal"});
    (void)ui::prop_float("Base offset", r.base_offset,
                         {.speed = 0.01F, .min = -1000.0F, .max = 1000.0F, .format = "%.2f m"},
                         {.reset = 0.0F, .tooltip = "Along the placement's up, times its scale (sink roots)"});
    (void)ui::prop_bool("Cast shadows", r.cast_shadows, {.reset = true});
    if (r.cast_shadows) {
        (void)ui::prop_float("Shadow distance", r.shadow_distance,
                             {.speed = 1.0F, .min = 0.0F, .max = 100000.0F, .format = "%.0f m"},
                             {.reset = 0.0F, .tooltip = "Farther placements cast no shadow (0 = no limit)"});
    }
    (void)ui::prop_float("LOD bias", r.lod_bias, {.speed = 0.05F, .min = -4.0F, .max = 4.0F, .format = "%.2f"},
                         {.reset = 0.0F});
    (void)ui::prop_float("Wind", r.wind_scale, {.speed = 0.02F, .min = 0.0F, .max = 4.0F, .format = "%.2f"},
                         {.reset = 1.0F});
}

} // namespace

template <>
struct ComponentInspector<scene::Biome> {
    static constexpr const char* title = "Biome";
    static constexpr const char* codec = "biome";
    static constexpr const char* icon = icon::trees;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& reg, entt::entity e, scene::Biome& b, const panels::InspectorState& state) {
        const auto* resolved = reg.try_get<scene::BiomeModels>(e);
        static constexpr std::string_view exts[] = {".gltf", ".glb"};
        const ui::AssetSpec models{.root = state.project_root, .extensions = exts};
        (void)ui::prop_u32("Seed", b.seed, {.min = 0, .max = 0x7FFFFFFF},
                           {.reset = 1U, .tooltip = "Changes every recipe's placements"});
        for (std::size_t i = 0; i < b.recipes.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            char title_buf[96];
            std::snprintf(title_buf, sizeof(title_buf), "Recipe %zu%s%s", i + 1,
                          b.recipes[i].name.empty() ? "" : ": ", b.recipes[i].name.c_str());
            ui::prop_separator(title_buf);
            draw_recipe(b.recipes[i], models,
                        resolved != nullptr && i < resolved->recipes.size() ? &resolved->recipes[i] : nullptr);
            ui::prop_begin("", nullptr, false, false);
            const bool remove = ui::button("Remove recipe");
            (void)ui::prop_end(false, false);
            ImGui::PopID();
            if (remove) {
                b.recipes.erase(b.recipes.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
        if (b.recipes.size() < scene::k_max_biome_recipes) {
            ui::prop_begin("", nullptr, false, false);
            if (ui::button("Add recipe")) b.recipes.emplace_back();
            (void)ui::prop_end(false, false);
        }
    }
};

void register_biome_inspector(InspectorRegistry& registry) {
    registry.add({.name = "biome",
                  .order = 1275,
                  .after = {"terrain"},
                  .icon = icon::trees,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::Biome>(state, r, e, true);
        }});
}

} // namespace engine::editor
