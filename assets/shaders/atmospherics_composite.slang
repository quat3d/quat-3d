// atmospherics_composite.slang — applies the participating media to the lit
// HDR image (ROADMAP R13.3 / R13.4, AtmosphericsPass), one thread per
// pixel at the render extent, between the lighting pass and the
// transparents. From the surface (or the sky) toward the camera:
//   1. aerial perspective (opaque pixels; Hillaire 2020's froxel volume at
//      the pixel's distance) — the sky already holds its own;
//   2. the volumetric clouds (quarter resolution, temporally accumulated,
//      upsampled from the texels of the pixel's depth class: the joint
//      bilateral upsample of lib/cloud_upsample.slang; only where the
//      clouds' depth is in front of the pixel);
//   3. the exponential height fog beyond the froxel grid's range, in closed
//      form (lit by the ambient and the unshadowed sun);
//   4. the integrated froxel fog (Wronski 2014 / Hillaire 2015) at the
//      pixel's distance.
// Each step is L = L_behind * T + S. The aerial perspective volume, the
// clouds and the froxel fog are stored in the HDR's pre-exposed units.

import aerial_perspective;
import atmosphere;
import cloud_upsample;
import fog;
import hdr; // hdr_store

// std140, 208 bytes; engine::renderer::AtmosphericsGpu.
struct Atmospherics {
    float4 inv_view_proj[4]; // clip -> world (jittered, as the HDR was rendered)
    float4 camera;           // xyz world (m), w unused
    float4 flags;            // x aerial perspective, y clouds, z froxel fog, w analytic height fog
    float4 scale;            // x unused, y pre-exposure, z fog far (m), w IBL intensity
    float4 height_fog;       // as FogFrame.height_fog
    float4 fog_albedo;       // rgb albedo
    float4 sun;              // xyz unit toward the light, w unused
    float4 sun_radiance;     // rgb (scene units)
    float4 ambient;          // rgb flat ambient radiance
    float4 atmosphere;       // x: 1 = the sun reaches the fog through the transmittance LUT
}
ConstantBuffer<Atmospherics> g_comp;

[format("rgba16f")] RWTexture2D<float4> g_hdr;
Texture2D    g_depth;
Texture2D    g_cloud;       // rgb luminance (sky units), a transmittance
Texture2D    g_cloud_depth; // r cloud depth (km), g depth class (km)
Texture3D    g_ap;
Texture3D    g_fog;
TextureCube  g_irradiance;
Texture2D    g_transmittance; // atmosphere LUT (atmosphere.x)
SamplerState g_linear; // bilinear, clamp

float4 mul_cols4(float4 cols[4], float4 v) {
    return cols[0] * v.x + cols[1] * v.y + cols[2] * v.z + cols[3] * v.w;
}

// The analytic height fog over [t0, t1] (m) along `dir` from the camera:
// L = L_behind T + albedo (ambient + sun phase) (1 - T), pre-exposed.
float3 apply_height_fog(float3 col, float3 dir, float t0, float t1) {
    float tau = height_fog_optical_depth(g_comp.height_fog, g_comp.camera.y, dir.y, t0, t1);
    if (tau <= 0.0) return col;
    float trans = exp(-tau);
    float3 sun_rad = g_comp.sun_radiance.rgb;
    if (g_comp.atmosphere.x > 0.5) {
        sun_rad *= fog_sun_transmittance(g_transmittance, g_linear, g_comp.sun.y);
    }
    float3 lin = fog_ambient(g_irradiance, g_linear, g_comp.ambient.rgb, g_comp.scale.w) +
                 sun_rad * fog_hg_phase(dot(dir, g_comp.sun.xyz), g_comp.height_fog.w);
    return col * trans + g_comp.fog_albedo.rgb * lin * (1.0 - trans) * g_comp.scale.y;
}

// The clouds at screen `uv` for a pixel whose scene lies at `pixel_km`
// (CLOUD_SKY_LIMIT_KM for the sky): the bilinear taps weighted by their
// class match, or, where none of them matches, the nearest texel of the
// pixel's class in the 3x3 around it; if the neighbourhood holds none (a
// surface thinner than a cloud texel), the nearest texel, which the
// depth test of the caller then keeps only in front of the surface.
// Returns rgb luminance and transmittance (a), and the cloud depth (km) in
// `cloud_km`.
float4 sample_clouds(float2 uv, float pixel_km, out float cloud_km) {
    uint cw = 0;
    uint ch = 0;
    g_cloud.GetDimensions(cw, ch);
    int2 size = int2(cw, ch);
    float2 p = uv * float2(size) - 0.5;
    int2 i0 = int2(floor(p));
    float2 f = p - float2(i0);
    float4 c = float4(0.0, 0.0, 0.0, 0.0);
    float km = 0.0;
    float wsum = 0.0;
    for (int k = 0; k < 4; ++k) {
        int2 o = int2(k & 1, k >> 1);
        int2 t = clamp(i0 + o, int2(0, 0), size - 1);
        float2 dc = g_cloud_depth.Load(int3(t, 0)).rg;
        float w = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) *
                  cloud_class_weight(dc.g, pixel_km);
        if (w > 0.0) {
            c += w * g_cloud.Load(int3(t, 0));
            km += w * dc.r;
            wsum += w;
        }
    }
    if (wsum > 1e-4) {
        cloud_km = km / wsum;
        return c / wsum;
    }
    int2 centre = clamp(int2(floor(uv * float2(size))), int2(0, 0), size - 1);
    int2 best = centre;
    float best_w = 0.0;
    float best_d2 = 1.0e9;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            int2 t = clamp(centre + int2(x, y), int2(0, 0), size - 1);
            float w = cloud_class_weight(g_cloud_depth.Load(int3(t, 0)).g, pixel_km);
            float2 d = (float2(t) + 0.5) - uv * float2(size);
            float d2 = dot(d, d);
            if (w > best_w || (w == best_w && w > 0.0 && d2 < best_d2)) {
                best = t;
                best_w = w;
                best_d2 = d2;
            }
        }
    }
    cloud_km = g_cloud_depth.Load(int3(best, 0)).r;
    return g_cloud.Load(int3(best, 0));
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
    float3 to_p = far_h.xyz / far_h.w - g_comp.camera.xyz;
    float dist = sky ? 1.0e9 : length(to_p);
    float3 dir = normalize(to_p);
    float3 col = g_hdr[coord].rgb;

    if (g_comp.flags.x > 0.5 && !sky) {
        float4 ap = sample_aerial_perspective(g_ap, g_linear, uv, dist * 0.001);
        col = col * ap.a + ap.rgb;
    }
    // The analytic height fog beyond the froxel grid covers [fog_t0, fog_t1].
    // A cloud in front of the surface splits it: the part behind the cloud
    // is applied before the cloud, the part in front after it, so fog behind
    // a cloud never veils it.
    float far_m = g_comp.scale.z;
    bool height_fog = g_comp.flags.w > 0.5;
    float fog_t0 = g_comp.flags.z > 0.5 ? far_m : 0.0;
    float fog_t1 = min(dist, 2.0e5);
    bool cloud = false;
    float4 c = float4(0.0, 0.0, 0.0, 1.0);
    float cloud_m = fog_t1;
    if (g_comp.flags.y > 0.5) {
        float cloud_km = 0.0;
        float4 cs = sample_clouds(uv, sky ? CLOUD_SKY_LIMIT_KM : dist * 0.001, cloud_km);
        if (sky || cloud_km * 1000.0 < dist) {
            cloud = true;
            c = cs;
            cloud_m = clamp(cloud_km * 1000.0, fog_t0, fog_t1);
        }
    }
    if (height_fog && cloud) col = apply_height_fog(col, dir, cloud_m, fog_t1);
    if (cloud) col = col * c.a + c.rgb;
    if (height_fog) col = apply_height_fog(col, dir, fog_t0, cloud_m);
    if (g_comp.flags.z > 0.5) {
        float4 f = sample_fog(g_fog, g_linear, uv, dist, far_m);
        col = col * f.a + f.rgb;
    }
    g_hdr[coord] = float4(hdr_store(col), 1.0);
}
