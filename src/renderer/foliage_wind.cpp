// Foliage wind bending — see include/engine/renderer/foliage_wind.hpp. Every
// operation here is mirrored in assets/shaders/lib/foliage_wind.slang (the
// GPU tests compare the two); keep them in step.

#include "engine/renderer/foliage_wind.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/weather/wind_field.hpp"

namespace engine::renderer {

namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;
// Sousa's wave rates (GPU Gems 3, ch. 16, listing 16-2): leaf edge (x, y)
// and branch (z, w), relative to the draw's base rate.
constexpr glm::vec4 k_wave_rates{1.975F, 0.793F, 0.375F, 0.193F};
// Position weights of the phases (per model-unit offset from the root):
// leaves change phase every few decimetres, branches over the crown (divided
// by its radius).
constexpr glm::vec3 k_leaf_phase{1.31F, 1.73F, 1.17F};
constexpr glm::vec3 k_branch_phase{0.71F, 0.37F, 0.53F};
// The cross-wind sway runs at this ratio of the natural frequency, so the
// tip traces a Lissajous loop rather than a line.
constexpr float k_cross_rate = 1.37F;
constexpr float k_cross_share = 0.5F;
// Where the wind is read: this fraction of the plant's height (the crown).
constexpr float k_profile_height = 0.66F;
// The plant's phase over the ground: a slow ramp plus a ripple across it, so
// neighbouring plants a few metres apart are out of step (no regular rows).
constexpr glm::vec2 k_phase_a{0.1031F, 0.0713F};
constexpr glm::vec2 k_phase_b{0.371F, -0.293F};

float frac(float x) { return x - std::floor(x); }

} // namespace

FoliageWindSettings tuned(const FoliageWindSettings& settings, const FoliageWindTuning& tuning,
                          float scale) {
    FoliageWindSettings s = settings;
    const auto clamp_scale = [](float v) {
        return std::isfinite(v) ? std::clamp(v, 0.0F, FoliageWindTuning::k_max_scale) : 0.0F;
    };
    const float on = tuning.enabled ? clamp_scale(scale) : 0.0F;
    s.bend *= on * clamp_scale(tuning.bend_scale);
    const float detail = on * clamp_scale(tuning.detail_scale);
    s.branch *= detail;
    s.flutter *= detail;
    return s;
}

FoliageWindDraw make_foliage_wind_part(const FoliageWindSettings& settings,
                                       const asset::Aabb& model_box, const glm::mat4& local) {
    const float height = model_box.max.y;
    const float radius = std::max({std::abs(model_box.min.x), std::abs(model_box.max.x),
                                   std::abs(model_box.min.z), std::abs(model_box.max.z)});
    if (!(height > 0.0F) || !settings.moves()) return {};
    const glm::mat4 inv = glm::inverse(local);
    const glm::vec3 root(inv * glm::vec4(0.0F, 0.0F, 0.0F, 1.0F));
    const glm::vec3 up = glm::mat3(inv) * glm::vec3(0.0F, 1.0F, 0.0F);
    if (!std::isfinite(root.x + root.y + root.z + up.x + up.y + up.z)) return {};
    return make_foliage_wind_draw(settings, root, up, height, radius);
}

asset::Aabb foliage_wind_bounds(const asset::Aabb& bounds, const FoliageWindDraw& draw) {
    const float pad = foliage_wind_reach(draw) * glm::length(glm::vec3(draw.up));
    if (!(pad > 0.0F)) return bounds;
    return {bounds.min - glm::vec3(pad), bounds.max + glm::vec3(pad)};
}

FoliageWindDraw make_foliage_wind_draw(const FoliageWindSettings& s, glm::vec3 root, glm::vec3 up,
                                       float height, float crown_radius) {
    FoliageWindDraw d;
    if (!s.moves() || !(height > 0.0F)) return d; // root.w = 0: no motion
    d.root = glm::vec4(root, height);
    d.up = glm::vec4(up, std::max(crown_radius, 1.0e-3F));
    d.bend = glm::vec4(std::max(s.bend, 0.0F), std::clamp(s.sway, 0.0F, 1.0F),
                       std::max(s.frequency_hz, 0.0F), std::max(s.branch, 0.0F));
    d.flutter = glm::vec4(std::max(s.flutter, 0.0F), std::max(s.flutter_hz, 0.0F), 0.0F, 0.0F);
    return d;
}

float foliage_instance_phase(glm::vec3 root_world) {
    const glm::vec2 xz(root_world.x, root_world.z);
    return glm::dot(xz, k_phase_a) + 0.5F * std::sin(glm::dot(xz, k_phase_b));
}

float foliage_smooth_wave(float x) {
    const float t = std::abs(frac(x + 0.5F) * 2.0F - 1.0F); // triangle wave in [0, 1]
    return t * t * (3.0F - 2.0F * t) * 2.0F - 1.0F;          // smoothed, centred
}

float foliage_bend_shape(float x) {
    return x * x * (6.0F - 4.0F * x + x * x) * (1.0F / 3.0F);
}

glm::vec3 foliage_wind_position(const FoliageWindDraw& draw, const glm::mat4& model,
                                glm::vec3 object_pos, const InstanceWindSample& wind) {
    const glm::vec3 p(model * glm::vec4(object_pos, 1.0F));
    if (!draw.moves()) return p;

    const glm::vec3 root(model * glm::vec4(glm::vec3(draw.root), 1.0F));
    const glm::vec3 up_v = glm::mat3(model) * glm::vec3(draw.up);
    const float scale = glm::length(up_v);
    if (!(scale > 0.0F)) return p;
    const glm::vec3 up = up_v / scale;
    const float height = draw.root.w * scale;
    const float radius = draw.up.w * scale;

    glm::vec3 d = p - root;
    const float h = glm::dot(d, up);
    const float x = std::clamp(h / height, 0.0F, 1.0F);
    const float r = glm::length(d - up * h);

    // The wind across the stem at the crown.
    const glm::vec3 v = glm::vec3(wind.x, 0.0F, wind.y) *
                        weather::wind_profile(k_profile_height * height);
    const glm::vec3 vt = v - up * glm::dot(v, up);
    const float u = glm::length(vt);
    const glm::vec3 dir = u > 1.0e-4F ? vt / u : glm::vec3(0.0F);
    const glm::vec3 across = glm::cross(up, dir);
    const float speed = u * (1.0F / k_foliage_wind_reference_speed);
    const float detail = std::min(speed, k_foliage_max_wind_factor);
    const float t = wind.w;
    const float phase = foliage_instance_phase(root);

    // Detail bending (Sousa): leaf edges and branches.
    // Phases in the plant's frame (the offset from its root in model units),
    // the same for every part of the plant whatever its local transform.
    const glm::vec3 rel = d / scale;
    const float leaf_phase = phase + glm::dot(rel, k_leaf_phase);
    const float branch_phase = phase + glm::dot(rel, k_branch_phase) / draw.up.w;
    const float base = t * draw.flutter.y;
    const float leaf_wave = foliage_smooth_wave((base + leaf_phase) * k_wave_rates.x) +
                            foliage_smooth_wave((base + leaf_phase) * k_wave_rates.y);
    const float branch_wave = foliage_smooth_wave((base + branch_phase) * k_wave_rates.z) +
                              foliage_smooth_wave((base + branch_phase) * k_wave_rates.w);
    const float reach = std::clamp(r / radius, 0.0F, 1.0F);
    const float branch_atten = reach * reach * x;
    const float leaf_atten = std::clamp(x * 4.0F, 0.0F, 1.0F);
    d += up * (draw.flutter.x * scale * detail * leaf_atten * leaf_wave);
    d += (up + dir * 0.5F) * (draw.bend.w * scale * detail * branch_atten * branch_wave);

    // Main bend: drag ~ speed^2, softly saturated, swaying at the natural
    // frequency along and across the wind.
    float mean = draw.bend.x * speed * speed;
    mean = mean / (1.0F + mean / k_foliage_max_deflection);
    const float sway = draw.bend.y;
    const float w = k_tau * draw.bend.z * t;
    const float along = std::clamp(mean * (1.0F + sway * std::sin(w + k_tau * phase)),
                                   -k_foliage_max_deflection, k_foliage_max_deflection);
    const float cross = std::clamp(mean * sway * k_cross_share *
                                       std::sin(w * k_cross_rate + k_tau * (phase + 0.25F)),
                                   -k_foliage_max_deflection, k_foliage_max_deflection);
    const float tip = height * foliage_bend_shape(x);
    const float length = glm::length(d);
    glm::vec3 bent = d + (dir * along + across * cross) * tip;
    const float bent_length = glm::length(bent);
    if (bent_length > 1.0e-6F) bent *= length / bent_length;
    return root + bent;
}

float foliage_wind_reach(const FoliageWindDraw& draw) {
    if (!draw.moves()) return 0.0F;
    const float main = draw.root.w * k_foliage_max_deflection * std::numbers::sqrt2_v<float>;
    const float detail =
        2.0F * k_foliage_max_wind_factor * (draw.flutter.x + 1.12F * draw.bend.w);
    return main + detail;
}

} // namespace engine::renderer
