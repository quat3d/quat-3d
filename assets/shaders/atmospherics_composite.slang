// atmospherics_composite.slang — applies the participating media to the lit
// HDR image (ROADMAP R13.3 / R13.4, AtmosphericsPass), one thread per
// pixel at the render extent, between the lighting pass and the
// transparents. From the surface (or the sky) toward the camera:
//   1. aerial perspective (opaque pixels; Hillaire 2020's froxel volume at
//      the pixel's distance) — the sky already holds its own;
//   2. the volumetric clouds (quarter resolution, temporally accumulated,
//      upsampled bilinearly; only where the clouds' depth is in front of
//      the pixel);
//   3. the exponential height fog beyond the froxel grid's range, in closed
//      form (lit by the ambient and the unshadowed sun) — on sky pixels only
//      when the aerial perspective volume integrates it for surfaces (R27.4);
//   4. the integrated froxel fog (Wronski 2014 / Hillaire 2015) at the
//      pixel's distance.
// Each step is L = L_behind * T + S. The aerial perspective volume, the
// clouds and the froxel fog are stored in the HDR's pre-exposed units.

import aerial_perspective;
import atmosphere;
import fog;
import hdr; // hdr_store
import media;

// std140, 208 bytes; engine::renderer::AtmosphericsGpu. The media terms are
// lib/media.slang's MediaFrame, shared with the transparents and particles.
struct Atmospherics {
    float4     inv_view_proj[4]; // clip -> world (jittered, as the HDR was rendered)
    MediaFrame media;
}
ConstantBuffer<Atmospherics> g_comp;

[format("rgba16f")] RWTexture2D<float4> g_hdr;
Texture2D    g_depth;
Texture2D    g_cloud;       // rgb luminance (sky units), a transmittance
Texture2D    g_cloud_depth; // km
Texture3D    g_ap;
Texture3D    g_fog;
TextureCube  g_irradiance;
Texture2D    g_transmittance; // atmosphere LUT (atmosphere.x)
SamplerState g_linear; // bilinear, clamp

float4 mul_cols4(float4 cols[4], float4 v) {
    return cols[0] * v.x + cols[1] * v.y + cols[2] * v.z + cols[3] * v.w;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint w = 0;
    uint h = 0;
    g_hdr.GetDimensions(w, h);
    if (tid.x >= w || tid.y >= h) return;
    int2 coord = int2(tid.xy);
    float2 uv = (float2(coord) + 0.5) / float2(w, h);
    float depth = g_depth.Load(int3(coord, 0)).r;
    bool sky = depth >= 1.0;
    float4 far_h = mul_cols4(g_comp.inv_view_proj, float4(uv * 2.0 - 1.0, sky ? 1.0 : depth, 1.0));
    float3 to_p = far_h.xyz / far_h.w - g_comp.media.camera.xyz;
    float dist = sky ? 1.0e9 : length(to_p);
    float3 dir = normalize(to_p);
    float3 col = g_hdr[coord].rgb;

    if (g_comp.media.flags.x > 0.5 && !sky) {
        float4 ap = sample_aerial_perspective(g_ap, g_linear, uv, dist * 0.001);
        col = col * ap.a + ap.rgb;
    }
    // The analytic height fog beyond the froxel grid covers [fog_t0, fog_t1]
    // (to the surface, or to where the ray meets the planet). A cloud in
    // front of the surface splits it: the part behind the cloud is applied
    // before the cloud, the part in front after it, so fog behind a cloud
    // never veils it.
    float far_m = g_comp.media.scale.z;
    bool analytic = g_comp.media.flags.w > 0.5 && (sky || g_comp.media.flags.w < 1.5);
    // Sky pixels with the fog in the AP volume (flags.w = 2): the clouds
    // carry the fog in front of them through that volume, so the fog goes
    // over the sky first, at its depth behind the air in front of it, and
    // the clouds over it: (sky T + S) cT + L_c.
    bool fog_before_clouds = sky && g_comp.media.flags.w > 1.5;
    float fog_t0 = g_comp.media.flags.z > 0.5 ? far_m : 0.0;
    float fog_t1 = min(dist, media_ground_distance_m(g_comp.media, dir.y));
    bool cloud = false;
    float4 c = float4(0.0, 0.0, 0.0, 1.0);
    float cloud_m = fog_t1;
    if (g_comp.media.flags.y > 0.5) {
        float cloud_km = g_cloud_depth.SampleLevel(g_linear, uv, 0.0).r;
        if (sky || cloud_km * 1000.0 < dist) {
            cloud = true;
            c = g_cloud.SampleLevel(g_linear, uv, 0.0);
            cloud_m = clamp(cloud_km * 1000.0, fog_t0, fog_t1);
        }
    }
    if (analytic && fog_before_clouds) {
        float4 hf = media_analytic_height_fog(g_comp.media, g_irradiance, g_transmittance,
                                              g_linear, dir, dist);
        col = media_fog_over_sky(g_comp.media, g_ap, g_linear, uv, dir, col, hf);
    } else if (analytic && cloud) {
        float4 hf = media_analytic_height_fog_range(g_comp.media, g_irradiance, g_transmittance,
                                                    g_linear, dir, cloud_m, fog_t1);
        col = col * hf.a + hf.rgb;
    }
    if (cloud) col = col * c.a + c.rgb;
    if (analytic && !fog_before_clouds) {
        float4 hf = media_analytic_height_fog_range(g_comp.media, g_irradiance, g_transmittance,
                                                    g_linear, dir, fog_t0, cloud_m);
        col = col * hf.a + hf.rgb;
    }
    if (g_comp.media.flags.z > 0.5) {
        float4 f = sample_fog(g_fog, g_linear, uv, dist, far_m);
        col = col * f.a + f.rgb;
    }
    g_hdr[coord] = float4(hdr_store(col), 1.0);
}
