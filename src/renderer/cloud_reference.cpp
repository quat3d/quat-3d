// The cloud layer's constants and the CPU mirror of lib/clouds.slang — see
// include/engine/renderer/cloud_reference.hpp. Every function follows its
// Slang twin operation for operation.

#include "engine/renderer/cloud_reference.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine::renderer {

namespace {

// Tile sizes relative to the base feature size (CloudSettings::size_km):
// the base volume's Perlin octave spans tile / 4 (about 2.5 x size_km / 4
// per cloud cluster), its Worley octaves tile / 8 .. tile / 32. The detail
// tile is base / 16 (1.56 km at the default size): its Worley cells, 780 /
// 390 / 195 m, are the billows that erode a cumulus' edges. At base / 8 the
// dominant octave was as large as the clouds and only shrank them (#157).
constexpr float k_base_tile_per_size = 2.5F;
constexpr float k_detail_tile_per_base = 1.0F / 16.0F;
constexpr float k_weather_tile_per_size = 7.0F;
constexpr float k_curl_km = 0.25F;     // detail displacement by the curl field
// lib/clouds.slang CLOUD_MIN_RENORM: the density renormalisation's largest gain is 1 / this.
constexpr float k_cloud_min_renorm = 0.2F;
// lib/clouds.slang CLOUD_EDGE_GAIN: the density reaches the core 2/3 of the way across the band.
constexpr float k_cloud_edge_gain = 1.5F;
// lib/clouds.slang CLOUD_EROSION_DEPTH / CLOUD_EROSION_LIFT.
constexpr float k_cloud_erosion_depth = 0.6F;
constexpr float k_cloud_erosion_lift = 0.35F;
constexpr float k_cirrus_tile_km = 45.0F;
constexpr float k_cirrus_drift = 2.5F; // jet-stream winds aloft vs the cumulus drift
constexpr float k_detail_drift = 0.35F; // detail churns faster than the base

[[nodiscard]] float saturate(float v) { return std::clamp(v, 0.0F, 1.0F); }
[[nodiscard]] float mix(float a, float b, float t) { return a + (b - a) * t; }
[[nodiscard]] float smoothstep(float e0, float e1, float x) {
    const float t = saturate((x - e0) / (e1 - e0));
    return t * t * (3.0F - 2.0F * t);
}

} // namespace

CloudLayerGpu make_cloud_layer(const CloudSettings& c, bool world_anchored,
                               const glm::vec3& camera, const CloudLights& lights) {
    CloudLayerGpu l;
    const glm::vec2 camera_km = glm::vec2(camera.x, camera.z) * 0.001F;
    glm::vec2 anchor = c.offset_km;
    glm::vec2 drift{0.0F};
    if (!world_anchored) {
        const float heading = glm::radians(c.wind_dir_deg);
        drift = glm::vec2(std::cos(heading), std::sin(heading)) * (c.wind_speed * c.time_s * 0.001F);
        anchor = camera_km - drift;
    } else {
        drift = camera_km - c.offset_km;
    }
    const float coverage = c.enabled ? saturate(c.coverage) : 0.0F;
    // A closing sky turns convective cells into layered cloud.
    const float type = mix(saturate(c.type), 0.3F, smoothstep(0.75F, 1.0F, coverage));
    const float size = std::max(c.size_km, 0.5F);
    const float base_tile = size * k_base_tile_per_size;
    l.shell = {std::max(c.bottom_km, 0.05F), std::max(c.thickness_km, 0.1F), coverage, type};
    l.medium = {std::max(c.density, 0.0F), k_cloud_albedo, saturate(c.detail),
                saturate(c.precipitation)};
    l.scale = {1.0F / base_tile, 1.0F / (base_tile * k_detail_tile_per_base),
               1.0F / (size * k_weather_tile_per_size), k_curl_km};
    l.offset = {anchor.x, anchor.y, -drift.x * k_detail_drift, -drift.y * k_detail_drift};
    const float cirrus = c.enabled ? saturate(c.cirrus_coverage) : 0.0F;
    l.cirrus = {cirrus, std::max(c.cirrus_altitude_km, c.bottom_km + c.thickness_km + 0.5F),
                std::max(c.cirrus_opacity, 0.0F), 1.0F / k_cirrus_tile_km};
    const glm::vec2 cirrus_anchor = camera_km - drift * k_cirrus_drift;
    l.cirrus_offset = {cirrus_anchor.x, cirrus_anchor.y, glm::length(drift) * 0.5F, 0.0F};
    l.octaves = {k_cloud_octave_a, k_cloud_octave_b, k_cloud_octave_c,
                 static_cast<float>(k_cloud_octaves)};
    l.phase = {0.8F, -0.3F, 0.25F, 1.0F};
    const glm::vec3 sun = glm::length(lights.sun_to) > 1e-6F ? glm::normalize(lights.sun_to)
                                                               : glm::vec3(0.0F, 1.0F, 0.0F);
    const glm::vec3 moon = glm::length(lights.moon_to) > 1e-6F ? glm::normalize(lights.moon_to)
                                                                : glm::vec3(0.0F, -1.0F, 0.0F);
    l.sun = {sun, std::max(lights.sun_irradiance, 0.0F)};
    l.moon = {moon, std::max(lights.moon_irradiance, 0.0F)};
    l.ground = {glm::clamp(lights.ground_albedo, glm::vec3(0.0F), glm::vec3(1.0F)), 0.0F};
    return l;
}

glm::vec3 cloud_ground_albedo(float snow) {
    const float s = std::isfinite(snow) ? saturate(snow) : 0.0F;
    return glm::mix(k_cloud_ground_albedo, k_cloud_snow_albedo, s);
}

namespace cloud_reference {

float hg_phase(float cos_theta, float g) {
    const float g2 = g * g;
    return (1.0F - g2) / (4.0F * std::numbers::pi_v<float> *
                          std::pow(std::max(1.0F + g2 - 2.0F * g * cos_theta, 1e-6F), 1.5F));
}

float cloud_phase(const CloudLayerGpu& l, float cos_theta, float c_pow) {
    return mix(hg_phase(cos_theta, l.phase.x * c_pow), hg_phase(cos_theta, l.phase.y * c_pow),
               l.phase.z);
}

glm::vec3 type_gradient(float type) {
    constexpr glm::vec3 k_stratus{0.06F, 0.08F, 0.20F};
    constexpr glm::vec3 k_stratocumulus{0.10F, 0.25F, 0.55F};
    constexpr glm::vec3 k_cumulus{0.10F, 0.40F, 0.95F};
    const float t = saturate(type);
    return t < 0.5F ? glm::mix(k_stratus, k_stratocumulus, t * 2.0F)
                    : glm::mix(k_stratocumulus, k_cumulus, t * 2.0F - 1.0F);
}

float height_profile(float h, float type, float precip) {
    glm::vec3 g = type_gradient(type);
    const float rain = saturate(precip);
    g.y = mix(g.y, 0.85F, rain);
    g.z = mix(g.z, 1.0F, rain);
    const float base = smoothstep(0.0F, g.x, h);
    const float top = 1.0F - saturate((h - g.y) / std::max(g.z - g.y, 1e-3F));
    return base * top;
}

float in_scatter_probability(float h, float d_lod) {
    // The talk's depth term only (see the shader for the vertical term).
    const float depth =
        0.05F + std::pow(saturate(d_lod), mix(0.5F, 2.0F, saturate((h - 0.3F) / 0.55F)));
    return saturate(depth);
}

glm::vec3 integrate_step(const glm::vec3& s, float sigma_t, float dt, float& trans) {
    const float step_trans = std::exp(-sigma_t * dt);
    const glm::vec3 contribution = sigma_t > 1e-6F ? (s - s * step_trans) / sigma_t : s * dt;
    const glm::vec3 out = trans * contribution;
    trans *= step_trans;
    return out;
}

float cirrus_transmitted(float tau, float mu_s, float mu_v) {
    const float d = mu_s - mu_v;
    if (std::abs(d) < 1e-3F * mu_v) {
        const float mu = 0.5F * (mu_s + mu_v);
        return tau / mu * std::exp(-tau / mu);
    }
    return mu_s / d * (std::exp(-tau / mu_s) - std::exp(-tau / mu_v));
}

float two_stream_transmittance(float tau) {
    return 1.0F / (1.0F + k_cloud_two_stream_gamma * std::max(tau, 0.0F));
}

float two_stream_streams(float tau, float tau_away) {
    const float gamma = k_cloud_two_stream_gamma;
    const float away = std::max(tau_away, 0.0F);
    return (1.0F + 2.0F * gamma * away) / (1.0F + gamma * (std::max(tau, 0.0F) + away));
}

glm::vec3 light_scattering(const CloudLayerGpu& l, const glm::vec3& irradiance, float sigma_s,
                           float tau, float tau_away, float cos_theta, float in_scatter) {
    const float direct = std::exp(-tau);
    const float gamma = k_cloud_two_stream_gamma;
    const float away = std::max(tau_away, 0.0F);
    const float t_slab = two_stream_transmittance(std::max(tau, 0.0F) + away);
    const float down = std::max(t_slab * (1.0F + gamma * away) - direct, 0.0F);
    const float up = t_slab * gamma * away;
    const float toward = 0.5F * (1.0F + cos_theta);
    constexpr float k_pi = 3.14159265358979323846F;
    return irradiance * (sigma_s * (cloud_phase(l, cos_theta, 1.0F) * direct +
                                    in_scatter * (toward * down + (1.0F - toward) * up) / k_pi));
}

namespace {

[[nodiscard]] glm::vec3 weather(const CloudLayerGpu& l, const cloud_noise::Volumes& n,
                                glm::vec2 xz) {
    const glm::vec2 p = xz + glm::vec2(l.offset.x, l.offset.y);
    const glm::vec4 w0 = cloud_noise::sample2d(n.weather, cloud_noise::k_weather_size, p * l.scale.z,
                                                    n.sub_texel_bits, n.filter_bias);
    const glm::vec2 q =
        glm::vec2(0.8F * p.x - 0.6F * p.y, 0.6F * p.x + 0.8F * p.y) * (l.scale.z * 2.71F);
    const glm::vec4 w1 = cloud_noise::sample2d(n.weather, cloud_noise::k_weather_size, q + 0.37F,
                                                    n.sub_texel_bits, n.filter_bias);
    const float field = w0.r * 0.7F + w1.r * 0.3F - 0.5F;
    const float global = l.shell.z;
    const float spread = 2.2F * std::min(global, 1.0F - global) + 0.15F;
    const float coverage = saturate(global + field * spread);
    const float type = saturate(l.shell.w + (w0.g - 0.5F) * 0.5F);
    const float precip = saturate(l.medium.w * (0.4F + 1.2F * w1.b));
    return {coverage, type, precip};
}

} // namespace

float detail_lod(const CloudLayerGpu& l, float footprint_km) {
    const float texel_km = 1.0F / (l.scale.y * static_cast<float>(cloud_noise::k_detail_size));
    const float max_lod = static_cast<float>(cloud_noise::k_detail_mips - 1);
    return std::clamp(std::log2(std::max(footprint_km, 1e-6F) / texel_km), 0.0F, max_lod);
}

float density(const CloudLayerGpu& l, const cloud_noise::Volumes& n, const glm::vec3& p,
              bool cheap, float detail_lod) {
    using cloud_noise::remap;
    const float h = (p.y - l.shell.x) / l.shell.y;
    if (h <= 0.0F || h >= 1.0F) return 0.0F;
    const glm::vec3 w = weather(l, n, glm::vec2(p.x, p.z));
    if (w.x <= 0.001F) return 0.0F;
    const float profile = height_profile(h, w.y, w.z);
    if (profile <= 0.0F) return 0.0F;
    const glm::vec3 anchored(p.x + l.offset.x, p.y, p.z + l.offset.y);
    const glm::vec4 b = cloud_noise::sample3d(n.base, cloud_noise::k_base_size, anchored * l.scale.x,
                                                n.sub_texel_bits, n.filter_bias);
    const float low_fbm = b.g * 0.625F + b.b * 0.25F + b.a * 0.125F;
    const float shape =
        saturate(remap(saturate(remap(b.r, low_fbm - 1.0F, 1.0F, 0.0F, 1.0F)),
                       cloud_noise::k_shape_lo, cloud_noise::k_shape_hi, 0.0F, 1.0F));
    const float cov = w.x * profile;
    const float depth = l.medium.z * k_cloud_erosion_depth;
    const float threshold = 1.0F - cov - depth * k_cloud_erosion_lift;
    const float renorm = k_cloud_edge_gain / std::max(cov, k_cloud_min_renorm);
    float d = saturate((shape - threshold) * renorm);
    if (d <= 0.0F || cheap) return d * (1.0F + 2.0F * w.z);
    const glm::vec4 cu = cloud_noise::sample2d(n.curl, cloud_noise::k_curl_size,
                                               glm::vec2(anchored.x, anchored.z) * l.scale.x * 4.0F,
                                               n.sub_texel_bits, n.filter_bias);
    const glm::vec2 c = glm::vec2(cu.r, cu.g) * 2.0F - 1.0F;
    glm::vec3 q(anchored.x + l.offset.z, p.y, anchored.z + l.offset.w);
    q.x += c.x * l.scale.w * (1.0F - h);
    q.z += c.y * l.scale.w * (1.0F - h);
    const glm::vec4 dn = cloud_noise::sample_detail(n, q * l.scale.y, detail_lod);
    const float high_fbm = dn.r * 0.625F + dn.g * 0.25F + dn.b * 0.125F;
    const float erode = mix(high_fbm, 1.0F - high_fbm, saturate(h * 6.0F));
    d = saturate((shape - depth * erode - threshold) * renorm);
    return d * (1.0F + 2.0F * w.z);
}

float shadow_transmittance(const CloudLayerGpu& l, const cloud_noise::Volumes& n,
                           const glm::vec3& offset_km, const glm::vec3& sun_dir, int steps,
                           float footprint_km) {
    if (l.shell.z <= 0.001F) return 1.0F;
    const float y0 = offset_km.y;
    const float bottom = l.shell.x;
    const float top = bottom + l.shell.y;
    if (sun_dir.y <= 1e-3F) return 1.0F;
    const float t_in = std::max((bottom - y0) / sun_dir.y, 0.0F);
    const float t_out = (top - y0) / sun_dir.y;
    constexpr float k_path_km = 80.0F;
    const float len = std::min(t_out - t_in, k_path_km);
    if (len <= 0.0F) return 1.0F;
    const float dt = len / static_cast<float>(steps);
    const float lod = detail_lod(l, std::max(footprint_km, dt));
    float depth = 0.0F;
    for (int i = 0; i < steps; ++i) {
        const glm::vec3 p = offset_km + sun_dir * (t_in + (static_cast<float>(i) + 0.5F) * dt);
        depth += density(l, n, p, false, lod) * dt;
    }
    const float tau = depth * l.medium.x;
    float t = 0.0F;
    float a = 1.0F;
    float b = 1.0F;
    float norm = 0.0F;
    const int octaves = static_cast<int>(l.octaves.w);
    for (int i = 0; i < 4; ++i) {
        if (i >= octaves) break;
        t += a * std::exp(-tau * b);
        norm += a;
        a *= l.octaves.x;
        b *= l.octaves.y;
    }
    return t / std::max(norm, 1e-6F);
}

float ambient_transmittance(const CloudLayerGpu& l, float tau) {
    (void)l;
    return two_stream_transmittance(tau);
}

glm::vec3 ambient_scattering(const CloudLayerGpu& l, const glm::vec3& sky, const glm::vec3& ground,
                             float tau_up, float tau_down) {
    // Each fills one hemisphere: the isotropic phase function takes half of each.
    return l.phase.w * 0.5F *
           (sky * ambient_transmittance(l, tau_up) + ground * ambient_transmittance(l, tau_down));
}

glm::vec3 ground_radiance(const CloudLayerGpu& l, const glm::vec3& sky, float sky_trans,
                          const glm::vec3& e_sun, float mu_sun, float sun_trans) {
    return glm::vec3(l.ground) * (sky * sky_trans + e_sun * (std::max(mu_sun, 0.0F) * sun_trans /
                                                              std::numbers::pi_v<float>));
}

float class_weight(float texel_km, float pixel_km) {
    const auto is_sky = [](float km) { return km >= 0.5F * k_cloud_sky_limit_km; };
    const bool ts = is_sky(texel_km);
    const bool ps = is_sky(pixel_km);
    if (ts || ps) return ts == ps ? 1.0F : 0.0F;
    const float rel = std::abs(texel_km - pixel_km) / std::max(pixel_km, 1e-3F);
    return saturate(1.0F - rel / k_cloud_class_range);
}

glm::vec4 class_tap_weights(glm::vec2 f, glm::vec4 tap_km, float pixel_km) {
    glm::vec4 w{(1.0F - f.x) * (1.0F - f.y), f.x * (1.0F - f.y), (1.0F - f.x) * f.y, f.x * f.y};
    for (int k = 0; k < 4; ++k) w[k] *= class_weight(tap_km[k], pixel_km);
    const float sum = w.x + w.y + w.z + w.w;
    return sum > 1e-4F ? w / sum : glm::vec4(0.0F);
}

} // namespace cloud_reference

} // namespace engine::renderer
