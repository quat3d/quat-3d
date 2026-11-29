// cirrus.slang — the high, thin ice-cloud layer above the volumetric clouds
// (ROADMAP R13.4): a 2D layer lit by single scattering transmitted through
// the slab, drawn behind the cumulus march (cloud_march.slang) and baked
// into the IBL probe (ibl_bake_env.slang). Its constants are the cirrus
// fields of lib/clouds.slang's CloudLayer.

import atmosphere;
import cloud_noise;
import clouds;

// Single scattering transmitted through a plane-parallel slab of optical
// depth tau, lit from above at cosine mu_s and seen from below at cosine
// mu_v, per unit of E w p (Chandrasekhar, "Radiative Transfer" (1960), the
// diffuse transmission of a slab):
//   mu_s / (mu_s - mu_v) (exp(-tau / mu_s) - exp(-tau / mu_v)),
// whose limit at mu_s = mu_v = mu is (tau / mu) exp(-tau / mu); for a thin
// slab both tend to tau / mu_v. CPU twin: cloud_reference::cirrus_transmitted.
public float cirrus_transmitted(float tau, float mu_s, float mu_v) {
    float d = mu_s - mu_v;
    if (abs(d) < 1e-3 * mu_v) {
        float mu = 0.5 * (mu_s + mu_v);
        return tau / mu * exp(-tau / mu);
    }
    return mu_s / d * (exp(-tau / mu_s) - exp(-tau / mu_v));
}

// ---------------------------------------------------------------------------
// Cirrus (high, thin ice cloud). A 2D layer at L.cirrus.y km: optical depth
// from the weather noise stretched along the wind and curl-distorted into
// streaks, lit by single scattering transmitted through the slab (the
// viewer is below it and the light above: cirrus_transmitted), plus the
// ambient sky. Returns rgb luminance and its transmittance in a. `view_r`:
// the viewer's distance from the planet centre (km; R27.4) - the layer is
// met where the ray from there crosses it, and a viewer at or above it sees
// none (the model is lit from above, seen from below).
// ---------------------------------------------------------------------------
public float4 cirrus_layer(CloudLayer L, Texture2D weather, Texture2D curl, SamplerState samp,
                           Texture2D transmittance_lut, SamplerState lut_samp, float3 dir,
                           float3 ambient_top, float view_r) {
    float r = view_r;
    float shell = ATMOS_GROUND_RADIUS + L.cirrus.y;
    if (L.cirrus.x <= 0.001 || dir.y <= 0.01 || r >= shell) return float4(0.0, 0.0, 0.0, 1.0);
    float disc = r * r * (dir.y * dir.y - 1.0) + shell * shell;
    float t = -r * dir.y + sqrt(max(disc, 0.0));
    float2 xz = dir.xz * t + L.cirrus_offset.xy;
    float2 c = curl.SampleLevel(samp, xz * L.cirrus.w * 0.5, 0.0).rg * 2.0 - 1.0;
    // Streaks: stretch across the drift direction.
    float2 uv = float2(xz.x * L.cirrus.w, xz.y * L.cirrus.w * 4.0) + c * 0.08;
    float4 w = weather.SampleLevel(samp, uv, 0.0);
    float4 w2 = weather.SampleLevel(samp, uv * 3.1 + L.cirrus_offset.z * L.cirrus.w, 0.0);
    float field = saturate(remap(w.b * 0.7 + w2.g * 0.3, 1.0 - L.cirrus.x, 1.0, 0.0, 1.0));
    float tau = field * L.cirrus.z;
    if (tau <= 1e-4) return float4(0.0, 0.0, 0.0, 1.0);
    float mu_v = max(sqrt(max(disc, 0.0)) / shell, 0.02); // cosine at the layer
    float3 lum = float3(0.0, 0.0, 0.0);
    float4 lights[2] = { L.sun, L.moon };
    for (int i = 0; i < 2; ++i) {
        float3 e = cloud_light_irradiance(transmittance_lut, lut_samp, lights[i], L.cirrus.y);
        float mu_s = max(lights[i].y, 0.02);
        if (all(e <= 0.0)) continue;
        // Ice crystals: strongly forward-scattering (halo lobes not modelled).
        float p = lerp(hg_phase(dot(dir, lights[i].xyz), 0.75), hg_phase(dot(dir, lights[i].xyz), -0.2), 0.2);
        lum += e * (p * cirrus_transmitted(tau, mu_s, mu_v));
    }
    float trans = exp(-tau / mu_v);
    lum += ambient_top * L.phase.w * (1.0 - trans);
    return float4(lum, trans);
}
