// ibl_bake_env.slang — bake the sky into an environment cubemap (Phase 7.6;
// atmosphere LUT path added in 11.1). One thread per cube texel; writes the
// sky radiance for that texel's world direction. sun_dir.w selects the model:
// 0 = procedural sky (no LUTs bound), 1 = physically-based sky-view LUT with a
// transmittance-tinted sun disc, so reflections and ambient match the
// background. The result feeds the irradiance + prefilter convolutions.
// R13.4: the LUT path bakes the volumetric clouds v2 (lib/clouds.slang, the
// layer and noise the cloud pass draws), so reflections and ambient light
// show the clouds of the sky.

import atmosphere;
import cloud_noise;
import clouds;
import cirrus;
import hdr;        // hdr_store
import ibl_common;
import sky;

// Must match SKY_LUT_BRIGHTNESS in lighting.slang.
static const float SKY_LUT_BRIGHTNESS = 8.0;

struct BakeParams {
    float4 sun_dir;  // xyz = direction to the sun, w = 1 to use the LUT sky
    float4 cloud_a;  // x = cloud march steps (0 = no clouds), y = the sky-view LUT's view
                     // radius (km; 0 = the reference height, R27.4), zw unused
    float4 cloud_b;  // x > 0: the dynamic probe's interleaved bake (#673): x = steps in the
                     // cycle, y = this step; the dispatch is blocks / steps workgroups of 8x8
                     // texels and workgroup g bakes block g * steps + step of the cube's
                     // 6 x 32 x 32 (k_ibl_env_blocks). x = 0: the tile / face-offset mode
    uint   face_size;   // pixels per cube face edge
    uint   face_offset; // first cube face this dispatch covers (dynamic IBL
                        // bakes per-face tiles; the full bake passes 0 and
                        // dispatches all 6 layers)
    uint   tile_x;      // texel offset of this dispatch's tile (0 = full face)
    uint   tile_y;
}
[[vk::push_constant]] BakeParams pc;

[format("rgba16f")] RWTexture2DArray<float4> g_out; // 6-layer cube as a 2D array
Texture2D    g_skyview;         // atmosphere LUTs (may be fallbacks)
Texture2D    g_transmittance;
SamplerState g_samp;
// R13.4 cloud layer + baked noise (fallbacks when cloud_a.x is 0).
ConstantBuffer<CloudLayer> g_layer;
Texture3D    g_base;
Texture3D    g_detail;
Texture2D    g_curl;
Texture2D    g_weather;
SamplerState g_noise_sampler;

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID, uint3 gid : SV_GroupID,
                  uint3 lid : SV_GroupThreadID) {
    bool interleaved = pc.cloud_b.x > 0.5;
    uint2 px = tid.xy + uint2(pc.tile_x, pc.tile_y);
    uint face = tid.z + pc.face_offset;
    bool first_step = pc.face_offset == 0 && pc.tile_x == 0 && pc.tile_y == 0;
    if (interleaved) {
        uint blocks_per_edge = pc.face_size / 8u;
        uint block = gid.x * uint(pc.cloud_b.x) + uint(pc.cloud_b.y);
        uint per_face = blocks_per_edge * blocks_per_edge;
        face = block / per_face;
        uint in_face = block % per_face;
        px = uint2(in_face % blocks_per_edge, in_face / blocks_per_edge) * 8u + lid.xy;
        first_step = pc.cloud_b.y < 0.5;
    }
    if (px.x >= pc.face_size || px.y >= pc.face_size || face >= 6u) {
        return;
    }
    float2 uv = (float2(px) + 0.5) / float(pc.face_size);
    float3 dir = cube_dir(face, uv);
    float3 sun = normalize(pc.sun_dir.xyz);

    // The maps hold radiance * 2^-e with e in alpha (decode_ibl, lib
    // hdr), e the sky-view LUT's own exponent: a moonless night
    // (~1e-8 HDR units) and noon both sit near 1 in RGBA16F (R22.2.1). The
    // first dispatch of a bake (face 0, tile 0) reads e from the LUT; the
    // dynamic probe's later steps read it back from that dispatch's texel,
    // so one cycle never mixes exponents while the LUT updates.
    float e = 0.0;
    if (pc.sun_dir.w > 0.5) {
        e = first_step ? g_skyview.Load(int3(0, 0, 0)).a : g_out[uint3(0, 0, 0)].a;
    }

    float3 radiance;
    if (pc.sun_dir.w > 0.5) {
        // Atmosphere from the LUT + the volumetric clouds marched per texel
        // (no temporal accumulation here: the convolutions that follow
        // integrate the per-texel jitter away).
        float3 sky_rgb = sample_skyview(g_skyview, g_samp, dir, sun, pc.cloud_a.y).rgb;
        float4 clouds = float4(0.0, 0.0, 0.0, 1.0);
        if (pc.cloud_a.x > 0.5) {
            CloudLayer L = g_layer;
            float3 ambient_top = cloud_sky_ambient(g_skyview, g_samp, sun, pc.cloud_a.y);
            float jitter = interleaved_gradient_noise(float2(px.x + face * pc.face_size, px.y));
            CloudRay ray = march_cloud_layer(L, g_base, g_detail, g_curl, g_weather,
                                             g_noise_sampler, g_transmittance, g_samp, dir, 1.0e9,
                                             jitter, ambient_top, pc.cloud_a.x,
                                             ATMOS_VIEW_HEIGHT - ATMOS_GROUND_RADIUS,
                                             // A cube texel's angle at the face centre.
                                             1.5707963 / float(pc.face_size));
            float4 ci = cirrus_layer(L, g_weather, g_curl, g_noise_sampler, g_transmittance, g_samp,
                                     dir, ambient_top, ATMOS_VIEW_HEIGHT);
            float3 lum = ray.lum + ray.trans * ci.rgb;
            float trans = ray.trans * ci.a;
            // Aerial perspective toward the clouds, from the transmittance
            // LUT: the air between dims them and the sky's in-scattering
            // replaces what they hide, in the layer's shadow from below it
            // (CloudRay::air_sun, #246).
            if (ray.weight_sum > 1e-4) {
                float d = ray.depth_sum / ray.weight_sum;
                float r = ATMOS_VIEW_HEIGHT;
                float rd = sqrt(r * r + d * d + 2.0 * r * d * dir.y);
                float mud = (r * dir.y + d) / rd;
                float3 t_ap = sample_transmittance(g_transmittance, g_samp, r, dir.y) /
                              max(sample_transmittance(g_transmittance, g_samp, rd, mud), 1e-4);
                float t = saturate(dot(t_ap, float3(1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0)));
                lum = lum * t + sky_rgb * ((1.0 - t) * (1.0 - trans) * ray.air_sun);
            }
            clouds = float4(lum, trans);
        }
        radiance = (sky_rgb * clouds.a + clouds.rgb) * SKY_LUT_BRIGHTNESS;
        float cos_sun = dot(dir, sun);
        if (cos_sun > 0.9998) {
            float3 sun_trans =
                sun_transmittance_above_ground(g_transmittance, g_samp, ATMOS_VIEW_HEIGHT, sun.y);
            radiance += sun_trans * clouds.a * 80.0 * smoothstep(0.9998, 0.99995, cos_sun);
        }
    } else {
        radiance = sky(dir, sun);
    }
    // The sun disc and bright emitters can exceed half range even scaled.
    g_out[uint3(px, face)] = float4(hdr_store(radiance * exp2(-e)), e);
}
