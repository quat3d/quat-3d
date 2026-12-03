// Inspector section: Buoyancy (ROADMAP R16.1, hull buoyancy R16.2; S9: one
// file per component). Registered by the generated inspectors.cpp; see
// inspectors/inspect.hpp.

#include <array>
#include <cstdio>

#include "engine/scene/ocean.hpp"
#include "inspect.hpp"

namespace engine::editor {

namespace {

constexpr std::array<ui::EnumItem, 2> k_hulls{{
    {static_cast<int>(scene::BuoyancyHull::collider), "Collider",
     "The entity's collider shape (box, sphere or capsule), scaled as its body"},
    {static_cast<int>(scene::BuoyancyHull::box), "Box", "The box below, around the centre of mass"},
}};

void draw_now(const entt::registry& r, entt::entity e) {
    const auto* rt = r.try_get<scene::BuoyancyRuntime>(e);
    if (rt == nullptr || rt->hull.indices.empty()) return;
    ui::prop_separator("Now");
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%zu triangles, %.3f m3", rt->hull.indices.size() / 3,
                  static_cast<double>(rt->hull.volume));
    ui::prop_value("Hull", buf, "The generated hull mesh and its volume", true);
    std::snprintf(buf, sizeof(buf), "%.1f %%  %.3f m3  %.2f m2", static_cast<double>(rt->forces.submerged_fraction) * 100.0,
                  static_cast<double>(rt->forces.submerged_volume), static_cast<double>(rt->forces.wetted_area));
    ui::prop_value("Submerged", buf, "Fraction and volume below the waves, wetted area", true);
    std::snprintf(buf, sizeof(buf), "%.0f %.0f %.0f N", static_cast<double>(rt->applied_force.x),
                  static_cast<double>(rt->applied_force.y), static_cast<double>(rt->applied_force.z));
    ui::prop_value("Force", buf, "Water force on the body at the last physics tick", true);
}

} // namespace

template <>
struct ComponentInspector<scene::Buoyancy> {
    static constexpr const char* title = "Buoyancy";
    static constexpr const char* codec = "buoyancy";
    static constexpr const char* icon = icon::cuboid;
    static constexpr bool property_grid = true;
    static void draw(entt::registry& r, entt::entity e, scene::Buoyancy& b) {
        const scene::Buoyancy d{};
        (void)ui::prop_enum("Hull", b.hull, k_hulls, {.reset = d.hull});
        if (b.hull == scene::BuoyancyHull::box) {
            (void)ui::prop_vec3("Half extents", b.half_extents,
                                {.speed = 0.01F, .min = 0.001F, .max = 500.0F, .format = "%.2f m"},
                                {.reset = d.half_extents,
                                 .tooltip = "Box around the centre of mass that displaces water"});
        }
        (void)ui::prop_float("Resolution", b.resolution_m,
                             {.speed = 0.01F, .min = 0.02F, .max = 50.0F, .format = "%.2f m"},
                             {.reset = d.resolution_m,
                              .tooltip = "Hull edge length: each vertex samples the waves"});
        (void)ui::prop_float("Volume scale", b.volume_scale, {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = d.volume_scale, .tooltip = "Hydrostatic pressure; below 1 the hull sits deeper"});
        ui::prop_separator("Hydrodynamics");
        (void)ui::prop_float("Pressure drag", b.pressure_drag, {.speed = 0.01F, .min = 0.0F, .max = 10.0F},
                             {.reset = d.pressure_drag, .tooltip = "Drag coefficient of faces moving into the water"});
        (void)ui::prop_float("Suction drag", b.suction_drag, {.speed = 0.01F, .min = 0.0F, .max = 10.0F},
                             {.reset = d.suction_drag, .tooltip = "Drag coefficient of faces moving away from it"});
        (void)ui::prop_float("Skin friction", b.skin_friction, {.speed = 0.01F, .min = 0.0F, .max = 10.0F},
                             {.reset = d.skin_friction, .tooltip = "Multiplier on the ITTC 1957 friction line"});
        (void)ui::prop_float("Added mass", b.added_mass, {.speed = 0.01F, .min = 0.0F, .max = 2.0F},
                             {.reset = d.added_mass, .tooltip = "Water the hull drags along, times the displaced mass"});
        (void)ui::prop_float("Linear drag", b.linear_drag,
                             {.speed = 0.01F, .min = 0.0F, .max = 50.0F, .format = "%.2f /s"},
                             {.reset = d.linear_drag, .tooltip = "Velocity damping when fully submerged"});
        (void)ui::prop_float("Angular drag", b.angular_drag,
                             {.speed = 0.01F, .min = 0.0F, .max = 50.0F, .format = "%.2f /s"},
                             {.reset = d.angular_drag, .tooltip = "Spin damping when fully submerged"});
        (void)ui::prop_bool("Wave-relative", b.wave_relative,
                            {.reset = d.wave_relative, .tooltip = "Drag through the waves' moving water, not still water"});
        (void)ui::prop_float("Slamming", b.slamming, {.speed = 0.01F, .min = 0.0F, .max = 4.0F},
                             {.reset = d.slamming, .tooltip = "Water-entry force on faces hitting the water"});
        (void)ui::prop_float("Slam intensity", b.slam_accel_max,
                             {.speed = 1.0F, .min = 1.0F, .max = 10000.0F, .format = "%.0f m/s2"},
                             {.reset = d.slam_accel_max, .tooltip = "Entry intensity that stops the hull outright"});
        draw_now(r, e);
    }
};

void register_buoyancy_inspector(InspectorRegistry& registry) {
    registry.add({.name = "buoyancy",
                  .order = 1570,
                  .icon = icon::cuboid,
                  .draw = [](panels::InspectorState& state, entt::registry& r, entt::entity e) {
            inspect<scene::Buoyancy>(state, r, e, true);
        }});
}

} // namespace engine::editor
