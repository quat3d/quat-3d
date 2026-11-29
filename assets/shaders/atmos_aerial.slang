// atmos_aerial.slang — fills the aerial perspective volume (ROADMAP
// R13.3 / R27.4, AerialPerspectivePass; Hillaire 2020 sec. 5.3, see
// lib/aerial_perspective.slang). One thread per screen texel column: march
// the view ray through the AP_SLICES depth slices (AP_SUBSTEPS sub-steps
// each), accumulating single scattering of each light through the
// transmittance LUT plus the multiple-scattering LUT's isotropic term,
// integrated analytically per step (Hillaire 2015's energy-conserving form),
// and write every slice on the way.
//
// R27.4:
//   - the ray starts at the camera's own altitude over the curved planet
//     (not a fixed view height), and each sample sees the lights at its own
//     zenith angle (Hillaire 2020's IntegrateScatteredLuminance), so a
//     camera kilometres up looks down through the right amount of air;
//   - the exponential height fog is a medium of the same march: its exact
//     optical depth per step (lib/fog.slang), lit exactly as the froxel fog
//     lights it (FogPass: the scene's directional light through the
//     transmittance LUT, here at each sample's altitude, with the
//     Henyey-Greenstein phase, plus the sky's ambient from the irradiance
//     cube), converted to the volume's units, so the two meet without a
//     step. It begins at `view.z` (the froxel fog's range when that grid
//     holds the near fog), so no distance counts it twice.

import atmosphere;
import aerial_perspective;
import fog;

// Mirrors engine::renderer::ApFrameGpu (std140, 240 bytes).
struct ApFrame {
    float4 inv_view_proj[4]; // clip -> world (unjittered), glm columns
    float4 sun;              // xyz unit toward the sun, w irradiance (rel.) x output scale
    float4 moon;             // xyz unit toward the moon, w likewise (0 = none)
    float4 view;             // x camera radius (km), y camera world height (m),
                             // z fog start distance (m), w height fog on (0/1)
    float4 height_fog;       // x extinction /m at base, y falloff /m, z base height (m), w HG g
    float4 fog_albedo;       // rgb scattering albedo
    float4 fog_sun;          // rgb the directional light's radiance (volume units), w unused
    float4 fog_ambient;      // rgb flat ambient (volume units), w IBL intensity (volume units)
    AtmosphereMedium medium;
}
ConstantBuffer<ApFrame> g_frame;

Texture2D                            g_transmittance;
TextureCube                          g_irradiance; // IBL diffuse (the fog's ambient)
Texture2D                            g_multiscatter;
SamplerState                         g_sampler;
[format("rgba16f")] RWTexture3D<float4> g_ap;

static const int AP_SUBSTEPS = 2;

float3 view_ray(float2 uv) {
    float2 ndc = uv * 2.0 - 1.0;
    float4 a = g_frame.inv_view_proj[0] * ndc.x + g_frame.inv_view_proj[1] * ndc.y +
               g_frame.inv_view_proj[2] * 1.0 + g_frame.inv_view_proj[3];
    float4 b = g_frame.inv_view_proj[0] * ndc.x + g_frame.inv_view_proj[1] * ndc.y +
               g_frame.inv_view_proj[2] * 0.5 + g_frame.inv_view_proj[3];
    return normalize(a.xyz / a.w - b.xyz / b.w);
}

// Light from one source reaching planet-centred point `pos` (km): the
// transmitted beam (rgb, 0 behind the planet) and the multiple-scattering
// LUT's isotropic in-scattering per unit scattering coefficient.
struct LightAt {
    float3 beam;
    float3 multi;
}

LightAt light_at(float3 pos, float4 light) {
    LightAt l;
    l.beam = float3(0.0, 0.0, 0.0);
    l.multi = float3(0.0, 0.0, 0.0);
    if (light.w <= 0.0) return l;
    float r = length(pos);
    float mu = dot(pos, light.xyz) / r;
    l.beam = sun_transmittance_above_ground(g_transmittance, g_sampler, r, mu) * light.w;
    l.multi = sample_multiscatter(g_multiscatter, g_sampler, r, mu) * light.w;
    return l;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= AP_SIZE || tid.y >= AP_SIZE) return;
    float2 uv = (float2(tid.xy) + 0.5) / float(AP_SIZE);
    float3 dir = view_ray(uv);
    float r0 = clamp(g_frame.view.x, ATMOS_GROUND_RADIUS + 1e-4, ATMOS_TOP_RADIUS - 1e-4);
    float3 origin = float3(0.0, r0, 0.0);
    float cam_y = g_frame.view.y;
    float fog_start_m = g_frame.view.z;
    bool fog_on = g_frame.view.w > 0.5 && g_frame.height_fog.x > 0.0;
    float g = g_frame.medium.mie.w;

    float cos_sun = dot(dir, g_frame.sun.xyz);
    float cos_moon = dot(dir, g_frame.moon.xyz);
    float pr_sun = rayleigh_phase(cos_sun);
    float pm_sun = mie_phase(cos_sun, g);
    float pr_moon = rayleigh_phase(cos_moon);
    float pm_moon = mie_phase(cos_moon, g);
    float3 fog_albedo = g_frame.fog_albedo.rgb;
    float3 fog_amb = fog_on ? fog_ambient(g_irradiance, g_sampler, g_frame.fog_ambient.rgb,
                                          g_frame.fog_ambient.w)
                            : float3(0.0, 0.0, 0.0);
    float pf_light = fog_hg_phase(dot(dir, g_frame.sun.xyz), g_frame.height_fog.w);

    float3 lum = float3(0.0, 0.0, 0.0);
    float3 trans = float3(1.0, 1.0, 1.0);
    float t = 0.0; // km
    for (uint k = 0; k < AP_SLICES; ++k) {
        float t_end = ap_depth_km((float(k) + 0.5) / float(AP_SLICES));
        float dt = (t_end - t) / float(AP_SUBSTEPS);
        for (int s = 0; s < AP_SUBSTEPS; ++s) {
            float3 pos = origin + dir * (t + dt * 0.5);
            float r = clamp(length(pos), ATMOS_GROUND_RADIUS + 1e-4, ATMOS_TOP_RADIUS);
            MediumSample m = sample_medium(g_frame.medium, r - ATMOS_GROUND_RADIUS);
            LightAt sun = light_at(pos, g_frame.sun);
            LightAt moon = light_at(pos, g_frame.moon);
            float3 scatter_total = m.rayleigh_scatter + m.mie_scatter.xxx;
            float3 src = m.rayleigh_scatter * (pr_sun * sun.beam + pr_moon * moon.beam) +
                         m.mie_scatter.xxx * (pm_sun * sun.beam + pm_moon * moon.beam) +
                         scatter_total * (sun.multi + moon.multi);
            float3 ext = m.extinction;

            // The height fog over the part of this step past its start: its
            // mean extinction (/km) from the exact optical depth.
            if (fog_on) {
                float t0_m = max(t * 1000.0, fog_start_m);
                float t1_m = (t + dt) * 1000.0;
                // On the curved planet (#222): the ray's height from the
                // camera's radius, exact between the step's ends.
                float tau = t1_m > t0_m ? height_fog_depth_curved(g_frame.height_fog, cam_y, r0,
                                                                  dir.y, t0_m, t1_m)
                                        : 0.0;
                if (tau > 0.0) {
                    float sigma = tau / dt;
                    // The light's beam through the air to this sample.
                    float mu = dot(pos, g_frame.sun.xyz) / length(pos);
                    float3 beam = intersects_ground(r, mu)
                                      ? float3(0.0, 0.0, 0.0)
                                      : sample_transmittance(g_transmittance, g_sampler, r, mu);
                    src += fog_albedo * sigma *
                           (g_frame.fog_sun.rgb * beam * pf_light + fog_amb);
                    ext += sigma;
                }
            }

            float3 step_trans = exp(-ext * dt);
            lum += trans * (src - src * step_trans) / max(ext, 1e-6);
            trans *= step_trans;
            t += dt;
        }
        g_ap[uint3(tid.xy, k)] = float4(lum, dot(trans, float3(1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0)));
    }
}
