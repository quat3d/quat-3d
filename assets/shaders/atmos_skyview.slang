// atmos_skyview.slang — per-frame sky-view LUT (Phase 11, Slice 11.1).
//
// Raymarches single scattering (Rayleigh + Mie phase) with the transmittance
// LUT, adding the multiple-scattering term per step. The result is a small
// lat-long image of the ATMOSPHERE for the current sun direction, with the
// lit planet surface below the horizon (R22.2.1: sun, Moon and night-sky
// irradiance through lib/atmosphere.slang's ground model). Clouds are
// deliberately NOT in this LUT — its resolution smears them; the volumetric
// cloud pass marches them (R13.4, lib/clouds.slang).
//
// R27.4: computed from the camera's own altitude through the `atmosphere`
// settings' medium. A camera kilometres up looks down through less air and
// sees the horizon dip; the uv mapping puts the horizon at this radius's
// horizon, and consumers sample with the same radius
// (AtmospherePass::skyview_radius_km).

import atmosphere;

// Mirrors SkyViewPush in atmosphere_pass.cpp (112 bytes).
struct PushConstants {
    float4 sun_direction;  // xyz: TOWARD the sun (y up), w: its extra-atmospheric
                           // irradiance relative to the LUT's unit sun (1)
    float4 moon_direction; // xyz: toward the Moon, w: its relative irradiance
    float4 night;          // x: night-sky floor irradiance (relative),
                           // y: the view's distance from the planet centre (km)
    AtmosphereMedium medium;
}
[[vk::push_constant]] PushConstants pc;

[[vk::binding(0)]] Texture2D           g_transmittance;
[[vk::binding(1)]] Texture2D           g_multiscatter;
[[vk::binding(2)]] SamplerState        g_samp;
[[vk::binding(3)]] [format("rgba16f")] RWTexture2D<float4> g_out;
[[vk::binding(4)]] Texture2D           g_sky_irradiance; // RGBA32F, Load only

static const int STEPS = 32;

// Irradiance on the ground from every light (relative to the unit sun),
// with the sun and the Moon at zenith cosines mu_sun and mu_moon.
float3 ground_irradiance(float mu_sun, float mu_moon) {
    float3 e = ground_irradiance_from(g_transmittance, g_sky_irradiance, g_samp, mu_sun,
                                      pc.sun_direction.w);
    e += ground_irradiance_from(g_transmittance, g_sky_irradiance, g_samp, mu_moon,
                                pc.moon_direction.w);
    return e + pc.night.x;
}

// A light's zenith cosine at the point a ray from radius r along `dir` (the
// LUT's frame) meets the ground `d` km away (R27.4): the ground seen near
// the horizon lies 50-200 km out, where the light stands higher or lower.
float zenith_cos_at_ground(float r, float d, float3 dir, float3 light_local) {
    return clamp((r * light_local.y + d * dot(dir, light_local)) / ATMOS_GROUND_RADIUS, -1.0, 1.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint width = 0;
    uint height = 0;
    g_out.GetDimensions(width, height);
    if (tid.x >= width || tid.y >= height) return;

    float2 uv = (float2(tid.xy) + 0.5) / float2(width, height);
    float r = skyview_radius(pc.night.y);
    float view_zenith = 0.0;
    float light_azimuth = 0.0;
    skyview_params_from_uv(uv, r, view_zenith, light_azimuth);

    float3 sun = normalize(pc.sun_direction.xyz);
    float sun_zenith_cos = sun.y;
    float sun_zenith_sin = sqrt(saturate(1.0 - sun_zenith_cos * sun_zenith_cos));

    // View direction in a frame where the sun's azimuth is +X.
    float3 dir = float3(sin(view_zenith) * cos(light_azimuth), cos(view_zenith),
                        sin(view_zenith) * sin(light_azimuth));
    float3 sun_local = float3(sun_zenith_sin, sun_zenith_cos, 0.0);

    float mu = dir.y;
    bool ground = intersects_ground(r, mu);
    float d = ground ? distance_to_ground(r, mu) : distance_to_top(r, mu);
    float3 throughput;
    float3 luminance =
        integrate_inscattering(pc.medium, g_transmittance, g_multiscatter, g_samp, r, mu,
                               sun_zenith_cos, dot(dir, sun_local), d, STEPS, throughput) *
        pc.sun_direction.w;

    // The whole image is scaled so the brightest plausible value stays near
    // 1 whatever the light level (RGBA16F keeps ~11 bits from 6e-5 up): the
    // ground irradiance is the reference. Every thread computes the same
    // scale; alpha carries log2(1 / scale) for decode_skyview.
    float3 moon = normalize(pc.moon_direction.xyz);
    float3 e_ground = ground_irradiance(sun.y, moon.y);
    float reference = max(max(e_ground.r, max(e_ground.g, e_ground.b)), 1e-30);
    float log_inv_scale = round(log2(reference)); // whole stops: exact in fp16

    // Ground-hitting rays: the Lambertian planet surface (the medium's
    // ground albedo: the far terrain's average), lit where the ray lands and
    // seen through the transmittance accumulated to it (its in-scattering is
    // already in `luminance`: aerial perspective).
    if (ground) {
        // The Moon in the LUT's frame (azimuth from the sun's; the LUT is
        // symmetric about the sun's vertical plane, so its side is folded).
        float2 sun_h = normalize(float2(sun.x, sun.z) + float2(1e-5, 0.0));
        float2 moon_h = normalize(float2(moon.x, moon.z) + float2(1e-5, 0.0));
        float cos_phi = dot(sun_h, moon_h);
        float moon_sin = sqrt(saturate(1.0 - moon.y * moon.y));
        float3 moon_local = float3(moon_sin * cos_phi, moon.y,
                                   moon_sin * sqrt(saturate(1.0 - cos_phi * cos_phi)));
        float3 e_hit = ground_irradiance(zenith_cos_at_ground(r, d, dir, sun_local),
                                         zenith_cos_at_ground(r, d, dir, moon_local));
        luminance += throughput * e_hit * pc.medium.ground.rgb / ATMOS_PI;
    } else {
        // The natural night sky (stars below the catalogue, airglow,
        // zodiacal light) as the uniform dome that puts the night floor's
        // illuminance on the ground: L = E / pi, ~3e-4 cd/m² (21.7
        // mag/arcsec², a dark site's zenith) for 1e-3 lux. R22.2.4 replaces
        // it with airglow and zodiacal light.
        luminance += pc.night.x / ATMOS_PI;
    }

    g_out[tid.xy] = float4(luminance * exp2(-log_inv_scale), log_inv_scale);
}
