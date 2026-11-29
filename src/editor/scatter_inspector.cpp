// Inspector UI of the R9.5 scatter data: the curve and surface domains of a
// Scatter, its ScatterMasks and its ScatterBrush. See scatter_inspector.hpp.

#include "scatter_inspector.hpp"

#include <cstdio>
#include <string>

#include <imgui.h>

#include "engine/scene/scatter.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

constexpr ui::DragSpec k_metres{.speed = 0.05F, .min = 0.0F, .max = 10000.0F, .format = "%.2f m"};

void draw_curve_ref(scene::ScatterCurveRef& ref) {
    (void)ui::prop_u32("Network", ref.network, {.min = 0, .max = 0x7FFFFFFF},
                       {.tooltip = "Curve network number (0: by spline id, or this entity's own spline)"});
    (void)ui::prop_u32("Spline id", ref.spline, {.min = 0, .max = 0x7FFFFFFF},
                       {.tooltip = "Spline::id to read (0: every spline of the network, or this entity's own)"});
}

} // namespace

void draw_scatter_curve(scene::ScatterCurve& c) {
    ui::prop_separator("Along curve");
    draw_curve_ref(c.source);
    static constexpr ui::EnumItem patterns[] = {
        {static_cast<int>(scene::ScatterCurvePattern::regular), "Regular", "Every spacing, jittered"},
        {static_cast<int>(scene::ScatterCurvePattern::poisson), "Poisson", "Random gaps, never below min spacing"},
    };
    (void)ui::prop_enum("Pattern", c.pattern, patterns);
    (void)ui::prop_float("Spacing", c.spacing, {.speed = 0.05F, .min = 0.01F, .max = 10000.0F, .format = "%.2f m"});
    if (c.pattern == scene::ScatterCurvePattern::poisson) {
        (void)ui::prop_float("Min spacing", c.min_spacing, k_metres);
    } else {
        (void)ui::prop_float("Jitter", c.jitter, {.min = 0.0F, .max = 1.0F, .format = "%.2f", .slider = true},
                             {.tooltip = "Fraction of a spacing each placement may move along the curve"});
    }
    (void)ui::prop_float("Phase", c.phase, {.speed = 0.05F, .format = "%.2f m"});
    (void)ui::prop_bool("Fit to ends", c.fit_to_ends,
                        {.tooltip = "Stretch the spacing so placements land on both ends (fence posts)"});
    (void)ui::prop_float("Start margin", c.start_margin, k_metres);
    (void)ui::prop_float("End margin", c.end_margin, k_metres);
    static constexpr ui::EnumItem aligns[] = {
        {static_cast<int>(scene::ScatterAlign::up), "Upright", "Random yaw (when Random yaw is on)"},
        {static_cast<int>(scene::ScatterAlign::tangent), "Along tangent", "+X follows the curve, +Y stays up"},
        {static_cast<int>(scene::ScatterAlign::frame), "Curve frame", "Rotation-minimising frame (slopes, ribbons)"},
    };
    (void)ui::prop_enum("Align", c.align, aligns);
    (void)ui::prop_float("Yaw jitter", c.yaw_jitter_deg, {.speed = 0.5F, .min = 0.0F, .max = 180.0F, .format = "%.1f°"});
    (void)ui::prop_u32("Skip tags", c.skip_tags, {.min = 0, .max = 0x7FFFFFFF},
                       {.tooltip = "Skip where the spline point's tags share a bit (gates)"});
    for (std::size_t i = 0; i < c.bands.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        char title[32];
        std::snprintf(title, sizeof(title), "Band %zu", i + 1);
        ui::prop_separator(title);
        scene::ScatterBand& b = c.bands[i];
        (void)ui::prop_range("Across", b.across, {.speed = 0.05F, .min = -10000.0F, .max = 10000.0F},
                             {.tooltip = "Offset range to the right of the curve"});
        (void)ui::prop_bool("Relative", b.relative, {.tooltip = "Across in half widths (-1 left edge, 1 right edge)"});
        (void)ui::prop_float("Spacing scale", b.spacing_scale, {.speed = 0.01F, .min = 0.01F, .max = 100.0F});
        (void)ui::prop_float("Band phase", b.phase, {.speed = 0.05F, .format = "%.2f m"});
        bool remove = false;
        ui::prop_begin("", nullptr, false, false);
        remove = ui::button("Remove band");
        (void)ui::prop_end(false, false);
        ImGui::PopID();
        if (remove) {
            c.bands.erase(c.bands.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    if (c.bands.size() < scene::k_scatter_max_bands) {
        ui::prop_begin("", nullptr, false, false);
        if (ui::button("Add band")) c.bands.push_back({});
        (void)ui::prop_end(false, false);
    }
}

void draw_scatter_surface(scene::ScatterSurface& s) {
    ui::prop_separator("On surface");
    (void)ui::prop_text("Mesh", s.mesh, {.tooltip = "\"primitive:<shape>\" (in this entity's frame) or a dynamic mesh id"},
                        true);
    (void)ui::prop_float("Density", s.density, {.speed = 0.01F, .min = 0.0F, .max = 1000.0F, .format = "%.2f / m²"});
    (void)ui::prop_float("Min spacing", s.min_spacing, k_metres);
    (void)ui::prop_range("Face normal", s.normal_deg, {.speed = 0.5F, .min = 0.0F, .max = 180.0F, .format = "%.0f°"},
                         {.tooltip = "Angle from up: 0-30 upward faces, 80-100 walls"});
}

void draw_scatter_masks(scene::ScatterMasks& m) {
    static constexpr ui::EnumItem kinds[] = {
        {static_cast<int>(scene::ScatterMaskKind::curve), "Near curve", nullptr},
        {static_cast<int>(scene::ScatterMaskKind::polygon), "Polygon", nullptr},
        {static_cast<int>(scene::ScatterMaskKind::box), "Box", nullptr},
        {static_cast<int>(scene::ScatterMaskKind::sphere), "Sphere", nullptr},
        {static_cast<int>(scene::ScatterMaskKind::paint), "Terrain paint", nullptr},
    };
    static constexpr ui::EnumItem modes[] = {
        {static_cast<int>(scene::ScatterMaskMode::exclude), "Exclude", "Nothing inside"},
        {static_cast<int>(scene::ScatterMaskMode::include), "Include", "Only inside (any include mask)"},
    };
    static constexpr ui::EnumItem channels[] = {
        {0, "Dirt", nullptr}, {1, "Gravel", nullptr}, {2, "Soil", nullptr}, {3, "Grass", nullptr}};
    for (std::size_t i = 0; i < m.masks.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        char title[32];
        std::snprintf(title, sizeof(title), "Mask %zu", i + 1);
        ui::prop_separator(title);
        scene::ScatterMask& mask = m.masks[i];
        (void)ui::prop_enum("Kind", mask.kind, kinds);
        (void)ui::prop_enum("Mode", mask.mode, modes);
        switch (mask.kind) {
        case scene::ScatterMaskKind::curve:
            draw_curve_ref(mask.curve);
            (void)ui::prop_float("Distance", mask.distance, k_metres);
            (void)ui::prop_float("Width factor", mask.width_factor, {.speed = 0.01F, .min = -100.0F, .max = 100.0F},
                                 {.tooltip = "Adds this many half widths of the curve (1 = its edge)"});
            break;
        case scene::ScatterMaskKind::polygon: {
            char pts[48];
            std::snprintf(pts, sizeof(pts), "%zu points (edit in the scene file or remote)", mask.polygon.size());
            ui::prop_value("Polygon", pts);
            (void)ui::prop_float("Outset", mask.distance, k_metres);
            break;
        }
        case scene::ScatterMaskKind::box:
            (void)ui::prop_vec3("Centre", mask.centre, {.speed = 0.1F});
            (void)ui::prop_vec3("Half extents", mask.half_extents, {.speed = 0.05F, .min = 0.0F, .max = 10000.0F});
            (void)ui::prop_float("Yaw", mask.yaw_deg, {.speed = 0.5F, .min = -360.0F, .max = 360.0F, .format = "%.1f°"});
            break;
        case scene::ScatterMaskKind::sphere:
            (void)ui::prop_vec3("Centre", mask.centre, {.speed = 0.1F});
            (void)ui::prop_float("Radius", mask.radius, k_metres);
            break;
        case scene::ScatterMaskKind::paint: {
            int channel = static_cast<int>(mask.channel);
            if (ui::prop_enum("Channel", channel, channels)) mask.channel = static_cast<std::uint32_t>(channel);
            (void)ui::prop_range("Weight", mask.range, {.speed = 0.01F, .min = 0.0F, .max = 1.0F});
            break;
        }
        }
        ui::prop_begin("", nullptr, false, false);
        const bool remove = ui::button("Remove mask");
        (void)ui::prop_end(false, false);
        ImGui::PopID();
        if (remove) {
            m.masks.erase(m.masks.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    if (m.masks.size() < scene::k_scatter_max_masks) {
        ui::prop_begin("", nullptr, false, false);
        if (ui::button("Add mask")) m.masks.push_back({});
        (void)ui::prop_end(false, false);
    }
}

void draw_scatter_brush(const entt::registry& r, entt::entity e, scene::ScatterBrush& b) {
    char buf[96];
    const auto* mesh = r.try_get<scene::InstancedMesh>(e);
    std::snprintf(buf, sizeof(buf), "%zu strokes, %zu placements (generation %u)", b.strokes.size(),
                  mesh != nullptr ? mesh->instances.size() : 0, b.generation);
    ui::prop_value("Layer", buf, "Paint with the scatter.stroke remote method / scatter_stroke MCP tool or Lua "
                                 "scatter.stroke; strokes replay in order");
    ui::prop_begin("", nullptr, false, false);
    if (ui::button("Undo stroke") && !b.strokes.empty()) (void)scene::undo_strokes(b, 1);
    ImGui::SameLine();
    if (ui::button("Clear")) (void)scene::undo_strokes(b, b.strokes.size());
    (void)ui::prop_end(false, false);
    (void)ui::prop_float("Min spacing", b.min_spacing, k_metres);
    (void)ui::prop_range("Scale", b.scale_range, {.speed = 0.01F, .min = 0.01F, .max = 100.0F});
    (void)ui::prop_bool("Random yaw", b.random_yaw);
    (void)ui::prop_float("Align to ground", b.align_to_normal, {.min = 0.0F, .max = 1.0F, .slider = true});
    (void)ui::prop_float("Mirrored", b.mirror, {.min = 0.0F, .max = 1.0F, .format = "%.2f", .slider = true});
    (void)ui::prop_float("Base offset", b.base_offset,
                         {.speed = 0.01F, .min = -100.0F, .max = 100.0F, .format = "%.2f x scale"});
    (void)ui::prop_range("Slope", b.slope_deg, {.speed = 0.5F, .min = 0.0F, .max = 90.0F, .format = "%.0f°"});
    (void)ui::prop_range("Height", b.height_m, {.speed = 1.0F, .min = -100000.0F, .max = 100000.0F, .format = "%.0f m"});
    (void)ui::prop_u32("Max instances", b.max_instances,
                       {.speed = 100.0F, .min = 0, .max = static_cast<int>(scene::k_scatter_instance_limit)});
}

void draw_scatter_status(const entt::registry& r, entt::entity e) {
    if (const auto* st = r.try_get<scene::ScatterStatus>(e); st != nullptr && !st->warning.empty()) {
        ui::prop_note(st->warning.c_str(), ui::tokens().warning);
    }
}

} // namespace engine::editor
