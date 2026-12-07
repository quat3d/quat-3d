#include "particle_inspector.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

#include <glm/glm.hpp>
#include <imgui.h>

#include "engine/scene/components.hpp"
#include "ui/icons.hpp"
#include "ui/metrics.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

namespace engine::editor {

namespace {

namespace r = renderer;

[[nodiscard]] float to_srgb(float c) {
    return c <= 0.0031308F ? c * 12.92F : 1.055F * std::pow(c, 1.0F / 2.4F) - 0.055F;
}

[[nodiscard]] float to_linear(float c) {
    return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F);
}

// The picker shows sRGB (what artists pick); the component stores linear.
bool color_srgb_alpha(const char* id, glm::vec4& linear) {
    glm::vec4 srgb(to_srgb(linear.r), to_srgb(linear.g), to_srgb(linear.b), linear.a);
    if (!ui::color_field(id, &srgb.x, /*alpha=*/true)) return false;
    linear = glm::vec4(to_linear(srgb.r), to_linear(srgb.g), to_linear(srgb.b), srgb.a);
    return true;
}

constexpr ui::DragSpec drag(float speed, float min, float max, const char* format) {
    return {.speed = speed, .min = min, .max = max, .format = format};
}

// A [min, max] pair with a reset arrow.
void range(const char* label, glm::vec2& v, const glm::vec2& def, float speed, float lo, float hi,
           const char* format, const char* tooltip = nullptr) {
    (void)ui::prop_range(label, v, drag(speed, lo, hi, format), {.reset = def, .tooltip = tooltip});
}

// Up to particle_curve_keys keys, one row each: the key's position (0 start,
// 1 end of life) and `edit`'s value widget. A row of +/- buttons grows and
// shrinks the curve.
template <typename Key, typename Edit>
void curve(const char* title, std::array<Key, r::particle_curve_keys>& keys, std::uint32_t& count,
           Edit&& edit) {
    ui::prop_separator(title);
    for (std::uint32_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        const std::string label = "Key " + std::to_string(i + 1);
        ui::prop_begin(label.c_str(), "Position along the particle's life (0 start, 1 end) and the value there",
                       false, false);
        ImGui::SetNextItemWidth(ui::scaled(64.0F));
        ImGui::DragFloat("##t", &keys[i].t, 0.01F, 0.0F, 1.0F, "t %.2f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0F);
        edit(keys[i]);
        (void)ui::prop_end(false, false);
        ImGui::PopID();
    }
    ui::prop_begin("", nullptr, false, false);
    ImGui::PushID(title);
    if (count < r::particle_curve_keys &&
        ui::button(ui::label(icon::plus, "Add key").c_str(), ui::ButtonKind::ghost)) {
        keys[count] = keys[count - 1];
        keys[count].t = 1.0F;
        ++count;
    }
    if (count > 1) {
        ImGui::SameLine();
        if (ui::button(ui::label(icon::trash_2, "Remove key").c_str(), ui::ButtonKind::ghost)) --count;
    }
    ImGui::PopID();
    (void)ui::prop_end(false, false);
}

constexpr std::array<ui::EnumItem, 4> k_shapes{{{0, "Point"}, {1, "Sphere"}, {2, "Box"}, {3, "Cone"}}};
constexpr std::array<ui::EnumItem, 2> k_blends{
    {{0, "Additive", "Light-emitting: sparks, fire"}, {1, "Alpha (OIT)", "Smoke, dust"}}};
constexpr std::array<ui::EnumItem, 2> k_lightings{{{0, "Unlit"}, {1, "Lit"}}};
constexpr std::array<ui::EnumItem, 2> k_spaces{
    {{0, "World", "Particles keep their world position when the emitter moves"},
     {1, "Local", "Particles move with the emitter"}}};

} // namespace

// Draws the emitter's fields as property-grid rows: the caller opens the grid
// (inspectors/particle_emitter.cpp sets property_grid).
void draw_particle_emitter(scene::ParticleEmitter& emitter, const std::filesystem::path& project_root) {
    r::ParticleEmitterSettings& s = emitter.settings;
    const r::ParticleEmitterSettings d{};

    (void)ui::prop_bool("Enabled", s.enabled,
                        {.reset = d.enabled,
                         .tooltip = "Off: no new particles; live ones finish their lifetime"});
    (void)ui::prop_u32("Seed", s.seed, {.speed = 1.0F, .min = 0, .max = 0x7FFFFFFF},
                       {.reset = d.seed, .tooltip = "The same seed makes the same particles"});
    s.seed &= 0x7FFFFFFFU;
    (void)ui::prop_u32("Max particles", s.max_particles,
                       {.speed = 8.0F, .min = 1, .max = static_cast<int>(r::particle_max_per_emitter)},
                       {.reset = d.max_particles,
                        .tooltip = "This emitter's share of the global particle pool (changing it "
                                   "restarts it)"});

    ui::prop_separator("Emission");
    (void)ui::prop_float("Rate", s.rate, drag(1.0F, 0.0F, 100000.0F, "%.1f / s"),
                         {.reset = d.rate, .tooltip = "Particles per second"});
    (void)ui::prop_u32("Burst count", s.burst_count,
                       {.speed = 1.0F, .min = 0, .max = static_cast<int>(r::particle_max_per_emitter)},
                       {.reset = d.burst_count, .tooltip = "Particles per burst (0: none)"});
    (void)ui::prop_float("Burst interval", s.burst_interval, drag(0.05F, 0.0F, 3600.0F, "%.2f s"),
                         {.reset = d.burst_interval, .tooltip = "0: a single burst when the emitter starts"});
    range("Lifetime", s.lifetime, d.lifetime, 0.05F, 0.01F, 600.0F, "%.2f s");

    ui::prop_separator("Shape");
    (void)ui::prop_enum("Shape", s.shape, k_shapes, {.reset = d.shape});
    if (s.shape == r::ParticleShape::sphere || s.shape == r::ParticleShape::cone) {
        (void)ui::prop_float("Radius", s.radius, drag(0.01F, 0.0F, 1000.0F, "%.2f m"),
                             {.reset = d.radius});
    }
    if (s.shape == r::ParticleShape::box) {
        (void)ui::prop_vec3("Half extents", s.box_half_extents, drag(0.01F, 0.0F, 1000.0F, "%.2f"),
                            {.reset = d.box_half_extents});
    }
    if (s.shape == r::ParticleShape::cone) {
        (void)ui::prop_float("Cone angle", s.cone_angle_deg,
                             {.speed = 0.5F, .min = 0.0F, .max = 90.0F, .format = "%.1f°",
                              .slider = true, .clamp = true},
                             {.reset = d.cone_angle_deg, .tooltip = "Half angle of the cone"});
    } else if (s.shape != r::ParticleShape::sphere) {
        (void)ui::prop_float("Spread", s.spread_deg,
                             {.speed = 0.5F, .min = 0.0F, .max = 180.0F, .format = "%.1f°",
                              .slider = true, .clamp = true},
                             {.reset = d.spread_deg, .tooltip = "Random deviation from the direction"});
    }
    if (s.shape != r::ParticleShape::sphere &&
        ui::prop_vec3("Direction", s.direction, drag(0.01F, -1.0F, 1.0F, "%.2f"),
                      {.reset = d.direction, .tooltip = "Emitter-local launch direction"}) &&
        glm::length(s.direction) > 1e-4F) {
        s.direction = glm::normalize(s.direction);
    }
    range("Speed", s.speed, d.speed, 0.05F, 0.0F, 1000.0F, "%.2f m/s");

    ui::prop_separator("Forces");
    (void)ui::prop_vec3("Gravity", s.gravity, drag(0.05F, -1000.0F, 1000.0F, "%.2f"),
                        {.reset = d.gravity, .tooltip = "World space, m/s²"});
    (void)ui::prop_float("Drag", s.drag, drag(0.01F, 0.0F, 100.0F, "%.2f / s"), {.reset = d.drag});

    ui::prop_separator("Appearance");
    range("Size", s.size, d.size, 0.01F, 0.001F, 1000.0F, "%.3f m", "Start width");
    range("Rotation", s.rotation_deg, d.rotation_deg, 1.0F, -3600.0F, 3600.0F, "%.0f°",
          "Start rotation");
    range("Spin", s.spin_deg, d.spin_deg, 1.0F, -3600.0F, 3600.0F, "%.0f°/s", "Angular velocity");
    curve("Size over life", s.size_curve, s.size_keys, [](r::ParticleSizeKey& k) {
        ImGui::DragFloat("##size", &k.size, 0.01F, 0.0F, 1000.0F, "x %.2f");
    });
    curve("Colour over life", s.color_curve, s.color_keys,
          [](r::ParticleColorKey& k) { (void)color_srgb_alpha("##color", k.color); });
    (void)ui::prop_float("Emissive", s.emissive, drag(0.05F, 0.0F, 1000.0F, "%.2f"),
                         {.reset = d.emissive, .tooltip = "Brightness multiplier of unlit particles (HDR)"});
    static constexpr std::array<std::string_view, 5> texture_exts = {".png", ".jpg", ".jpeg", ".ktx2", ".exr"};
    (void)ui::prop_asset("Texture", s.texture, ui::AssetSpec{.root = project_root, .extensions = texture_exts},
                         {.reset = d.texture,
                          .tooltip = "Flipbook atlas under assets/ (empty: a soft disc). Red: the file is missing."});
    glm::vec2 grid(static_cast<float>(s.flipbook_grid.x), static_cast<float>(s.flipbook_grid.y));
    if (ui::prop_vec2("Flipbook", grid, drag(0.1F, 1.0F, 64.0F, "%.0f"),
                      {.reset = glm::vec2(static_cast<float>(d.flipbook_grid.x),
                                          static_cast<float>(d.flipbook_grid.y)),
                       .tooltip = "Atlas columns x rows"})) {
        s.flipbook_grid = glm::uvec2(
            static_cast<std::uint32_t>(std::clamp(std::lround(grid.x), 1L, 64L)),
            static_cast<std::uint32_t>(std::clamp(std::lround(grid.y), 1L, 64L)));
    }
    (void)ui::prop_u32("Frames", s.flipbook_frames,
                       {.speed = 0.2F, .min = 1, .max = static_cast<int>(s.flipbook_grid.x * s.flipbook_grid.y)},
                       {.reset = d.flipbook_frames, .tooltip = "Cells used, row by row"});
    (void)ui::prop_float("FPS", s.flipbook_fps, drag(0.1F, 0.0F, 240.0F, "%.1f"),
                         {.reset = d.flipbook_fps,
                          .tooltip = "0: play the frames once over each particle's lifetime"});

    ui::prop_separator("Rendering");
    (void)ui::prop_enum("Blend", s.blend, k_blends, {.reset = d.blend});
    (void)ui::prop_enum("Lighting", s.lighting, k_lightings, {.reset = d.lighting});
    (void)ui::prop_enum("Space", s.space, k_spaces, {.reset = d.space});
    (void)ui::prop_float("Soft distance", s.soft_distance, drag(0.01F, 0.0F, 100.0F, "%.2f m"),
                         {.reset = d.soft_distance,
                          .tooltip = "Depth fade near geometry (0: hard edges)"});
    (void)ui::prop_bool("Sort back to front", s.sort, {.reset = d.sort, .tooltip = "Stable draw order"});

    ui::prop_separator("Collision");
    (void)ui::prop_bool("Collide with depth buffer", s.collide,
                        {.reset = d.collide, .tooltip = "On-screen geometry only"});
    if (s.collide) {
        (void)ui::prop_float("Bounce", s.bounce,
                             {.speed = 0.01F, .min = 0.0F, .max = 1.0F, .format = "%.2f",
                              .slider = true, .clamp = true},
                             {.reset = d.bounce, .tooltip = "Restitution of the normal velocity"});
        (void)ui::prop_float("Friction", s.friction,
                             {.speed = 0.01F, .min = 0.0F, .max = 1.0F, .format = "%.2f",
                              .slider = true, .clamp = true},
                             {.reset = d.friction,
                              .tooltip = "Fraction of tangential velocity lost per contact"});
    }
}

} // namespace engine::editor
