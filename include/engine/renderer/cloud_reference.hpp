#pragma once

// The volumetric cloud layer's GPU constants and the CPU reference of its
// math (ROADMAP R13.4; lib/clouds.slang).
//
// CloudLayerGpu is the one block every cloud shader reads (the march, the
// cloud shadow map). make_cloud_layer() builds it from the frame's
// CloudSettings (after scene::frame_clouds applied the weather) and its
// lights. The functions below mirror lib/clouds.slang operation for
// operation so tests can check the shaders against them: the
// energy-conserving step integration (Hillaire 2015), Wrenninge's
// multiple-scattering octaves, the dual-lobe phase function, the
// Nubis density (reading the CPU-baked noise of cloud_noise.hpp with the
// GPU's filtering) and the cloud shadow transmittance.

#include <cstdint>

#include <glm/glm.hpp>

#include "engine/renderer/cloud_noise.hpp"
#include "engine/renderer/cloud_settings.hpp"

namespace engine::renderer {

// Mirrors CloudLayer in lib/clouds.slang (std140, 176 bytes).
struct CloudLayerGpu {
    glm::vec4 shell{0.0F};         // base km, thickness km, coverage, type
    glm::vec4 medium{0.0F};        // extinction /km, albedo, detail erosion, precipitation
    glm::vec4 scale{0.0F};         // 1/base tile km, 1/detail tile km, 1/weather tile km, curl km
    glm::vec4 offset{0.0F};        // base offset km (xy), detail offset km (zw)
    glm::vec4 cirrus{0.0F};        // coverage, altitude km, optical depth, 1/tile km
    glm::vec4 cirrus_offset{0.0F}; // offset km (xy), detail drift km (z)
    glm::vec4 octaves{0.0F};       // a, b, c, count
    glm::vec4 phase{0.0F};         // forward g, backward g, backward weight, ambient scale
    glm::vec4 sun{0.0F};           // toward the sun, extra-atmospheric irradiance (rel.)
    glm::vec4 moon{0.0F};          // toward the moon, irradiance (rel., 0 = none)
    glm::vec4 ground{0.0F};        // ground albedo (rgb; the bounce light), unused
};
static_assert(sizeof(CloudLayerGpu) == 176, "must match CloudLayer in lib/clouds.slang");

// Multiple-scattering octaves (Wrenninge et al. 2013; Hillaire 2016 uses the
// same values): energy-conserving because a <= b. Since #341 they only soften
// the cloud shadow map's transmittance (cloud_octave_transmittance); the
// cloud's own multiple scattering is the two-stream term.
inline constexpr float k_cloud_octave_a = 0.5F;
inline constexpr float k_cloud_octave_b = 0.5F;
inline constexpr float k_cloud_octave_c = 0.5F;
inline constexpr int   k_cloud_octaves = 3;
// The cloud droplets' asymmetry parameter g for the two-stream multiple
// scattering (water clouds: 0.8-0.85, Stephens AT622 sec. 15; #341).
inline constexpr float k_cloud_asymmetry = 0.85F;
// lib/clouds.slang CLOUD_TWO_STREAM_GAMMA: the Eddington closure's
// gamma1 = gamma2 at single-scattering albedo 1, 3 (1 - g) / 4 (Meador &
// Weaver 1980; Toon et al. 1989, Table 1).
inline constexpr float k_cloud_two_stream_gamma = 0.75F * (1.0F - k_cloud_asymmetry);
// Single-scattering albedo of cloud droplets in the visible (absorption is
// negligible; Hillaire 2016).
inline constexpr float k_cloud_albedo = 0.99F;
// Diffuse albedo of the ground under the clouds, which lights their bases
// (lib/clouds.slang cloud_ground_radiance): vegetated land when bare (~0.15
// broadband, greener than it is red or blue), the weather surface layer's
// snow (lib/weather_surface.slang SNOW_ALBEDO) when covered.
inline constexpr glm::vec3 k_cloud_ground_albedo{0.13F, 0.16F, 0.09F};
inline constexpr glm::vec3 k_cloud_snow_albedo{0.83F, 0.86F, 0.90F};

// The ground albedo for a weather's accumulated snow cover (0..1).
[[nodiscard]] glm::vec3 cloud_ground_albedo(float snow);

struct CloudLights {
    glm::vec3 sun_to{0.0F, 1.0F, 0.0F}; // unit, toward the sun
    float     sun_irradiance = 1.0F;     // extra-atmospheric, relative to the reference sun
    glm::vec3 moon_to{0.0F, -1.0F, 0.0F};
    float     moon_irradiance = 0.0F;    // 0 = no moon
    // The ground below, which reflects the lights back up into the bases.
    glm::vec3 ground_albedo = k_cloud_ground_albedo;
};

// The frame's layer. `clouds` is the frame's CloudSettings (frame_clouds);
// `world_anchored` is true when its offset_km already anchors the field to
// the world (scenes with weather); otherwise the drift is wind_speed x
// time_s along wind_dir_deg and the camera's position anchors it here.
[[nodiscard]] CloudLayerGpu make_cloud_layer(const CloudSettings& clouds, bool world_anchored,
                                             const glm::vec3& camera, const CloudLights& lights);

namespace cloud_reference {

[[nodiscard]] float hg_phase(float cos_theta, float g);
[[nodiscard]] float cloud_phase(const CloudLayerGpu& l, float cos_theta, float c_pow);
// lib/clouds.slang cloud_type_gradient / cloud_height_profile: the type's
// gradient (x base fully covered, y top fade start, z top fade end) and the
// share of the coverage left at height fraction h for that type and
// precipitation (which deepens every type).
[[nodiscard]] glm::vec3 type_gradient(float type);
[[nodiscard]] float height_profile(float h, float type, float precip = 0.0F);
// lib/clouds.slang cloud_in_scatter_probability (Nubis 2017's depth term).
[[nodiscard]] float in_scatter_probability(float h, float d_lod);

// Hillaire 2015's step integration: returns trans x (S - S e^{-sigma dt}) /
// sigma and multiplies `trans` by e^{-sigma dt}.
[[nodiscard]] glm::vec3 integrate_step(const glm::vec3& s, float sigma_t, float dt, float& trans);

// lib/clouds.slang cloud_two_stream_transmittance: a non-absorbing slab's
// two-stream diffuse transmittance, 1 / (1 + gamma tau): the form of
// Stephens' eq. 15.20b (AT622 notes sec. 15) with the Eddington gamma1
// (Toon et al. 1989, Table 1), gamma = k_cloud_two_stream_gamma.
[[nodiscard]] float two_stream_transmittance(float tau);
// The two-stream fluxes F- + F+ (per unit incident flux) at optical depth
// `tau` from the lit side of a non-absorbing slab with `tau_away` beyond
// (Stephens, AT622 notes sec. 15, Example 15.3): (1 + 2 gamma tau_away) /
// (1 + gamma (tau + tau_away)), gamma = k_cloud_two_stream_gamma. With tau_away = 0 it
// is the slab's transmittance (two_stream_transmittance).
[[nodiscard]] float two_stream_streams(float tau, float tau_away);
// One light's in-scattered radiance (per unit length, before integration):
// single scattering of the direct beam plus the two-stream diffuse light of
// the stream travelling toward the viewer (F- less the direct beam looking
// toward the light, F+ looking away, blended by (1 + cos_theta) / 2; each
// F / pi), weighted by `in_scatter` (lib/clouds.slang cloud_light_scattering).
[[nodiscard]] glm::vec3 light_scattering(const CloudLayerGpu& l, const glm::vec3& irradiance,
                                         float sigma_s, float tau, float tau_away,
                                         float cos_theta, float in_scatter = 1.0F);

// lib/cirrus.slang cirrus_transmitted: single scattering transmitted through
// a slab of optical depth tau lit from above (cosine mu_s) and seen from
// below (cosine mu_v), per unit of E w p (Chandrasekhar 1960).
[[nodiscard]] float cirrus_transmitted(float tau, float mu_s, float mu_v);

// lib/clouds.slang cloud_detail_lod: the detail volume's mip level for a
// sample whose footprint is `footprint_km` wide.
[[nodiscard]] float detail_lod(const CloudLayerGpu& l, float footprint_km);

// Density at camera-relative p (xz km, y altitude km) from CPU-baked noise,
// the detail read at mip level `detail_lod`.
[[nodiscard]] float density(const CloudLayerGpu& l, const cloud_noise::Volumes& noise,
                            const glm::vec3& p, bool cheap, float detail_lod = 0.0F);

// lib/clouds.slang cloud_shadow_transmittance (`footprint_km`: the width
// each sample stands for, e.g. the shadow map's texel).
[[nodiscard]] float shadow_transmittance(const CloudLayerGpu& l, const cloud_noise::Volumes& noise,
                                         const glm::vec3& offset_km, const glm::vec3& sun_dir,
                                         int steps, float footprint_km);

// lib/clouds.slang cloud_ambient_transmittance: the share of a diffuse
// field crossing optical depth tau that reaches a sample, the two-stream
// transmittance (two_stream_transmittance; 1 at tau = 0).
[[nodiscard]] float ambient_transmittance(const CloudLayerGpu& l, float tau);

// lib/clouds.slang cloud_ambient: the ambient radiance a sample scatters
// (isotropically) from the sky filling the upper hemisphere (through tau_up)
// and the ground filling the lower one (tau_down).
[[nodiscard]] glm::vec3 ambient_scattering(const CloudLayerGpu& l, const glm::vec3& sky,
                                           const glm::vec3& ground, float tau_up, float tau_down);

// lib/clouds.slang cloud_ground_radiance: the Lambertian ground's radiance
// under sky radiance `sky` through the layer (`sky_trans`) and sun
// irradiance `e_sun` at cosine `mu_sun` through its shadow (`sun_trans`).
[[nodiscard]] glm::vec3 ground_radiance(const CloudLayerGpu& l, const glm::vec3& sky,
                                        float sky_trans, const glm::vec3& e_sun, float mu_sun,
                                        float sun_trans);

// lib/cloud_upsample.slang: the limit stored for an open-sky cloud texel
// and the class weight of a texel marched to `texel_km` for a pixel whose
// scene lies at `pixel_km` (the depth-aware upsample, #157).
inline constexpr float k_cloud_sky_limit_km = 6.0e4F;
inline constexpr float k_cloud_class_range = 0.25F;
[[nodiscard]] float class_weight(float texel_km, float pixel_km);
// lib/cloud_upsample.slang cloud_class_tap_weights: the four bilinear taps'
// weights at fractional position `f` (taps (0,0), (1,0), (0,1), (1,1), with
// depth classes `tap_km`), each times its class match with `pixel_km`,
// renormalised; all zero when none matches.
[[nodiscard]] glm::vec4 class_tap_weights(glm::vec2 f, glm::vec4 tap_km, float pixel_km);

} // namespace cloud_reference

} // namespace engine::renderer
