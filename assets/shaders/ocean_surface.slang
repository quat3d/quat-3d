// ocean_surface.slang — the FFT ocean's surface (R16.1, OceanSurfacePass):
// single-layer water shading over the opaque scene.
//
// Vertex: a CDLOD patch vertex (Strugar 2009; engine::renderer::ocean_vertex
// is the CPU reference) morphed toward the next level's grid with distance,
// displaced by the three cascades (mip level from the vertex spacing, so the
// short waves fade out where the grid cannot carry them).
//
// Fragment, from the cascades' slopes at the undisplaced point:
//   reflection   Fresnel (water, F0 = 0.02) of the sky / IBL, replaced by a
//                screen-space trace of the opaque scene where it hits; the
//                sun's GGX highlight; roughness grows with the slope variance
//                the mip chain averaged away (LEAN mapping: Olano & Baker,
//                "LEAN Mapping", I3D 2010; Bruneton, Neyret & Holzschuch,
//                "Real-time Realistic Ocean Lighting using Seamless
//                Transitions from Geometry to BRDF", Eurographics 2010);
//   refraction   the opaque scene behind, offset by the slope, attenuated by
//                Beer-Lambert absorption over the water it crosses, plus
//                single scattering of the refracted sun and the sky in the
//                water column (closed form for a homogeneous slab; Premoze &
//                Ashikhmin, "Rendering Natural Waters", CGF 20(4), 2001);
//   subsurface   light through thin crests toward a viewer facing the sun
//                (Mihelich & Tcheblokov, "Wakes, Explosions and Lighting:
//                Interactive Water Simulation in Atlas", GDC 2019);
//   foam         the cascades' persistent Jacobian foam, and surf where the
//                water thins out over the shore (the scene depth behind it),
//                broken up by noise and lit as a white diffuse layer;
// then the frame's aerial perspective and fog in front, like every surface.

import hdr;
import velocity; // surface_velocity(): the velocity.hpp convention
import instancing; // instance_index(), vertex_index(): Vulkan builtins without DrawParameters
import media;
import pbr;
import ocean_common;
import probe_volume;
import gi_lookup;

// Mirrors engine::renderer::OceanSurfaceFrameGpu (std140, 416 bytes).
struct OceanSurfaceFrame {
    float4x4 view_proj;      // jittered, eye-relative
    float4x4 inv_view_proj;  // its inverse: depth -> eye-relative position
    float4x4 prev_view_proj; // last frame's unjittered, relative to this frame's eye
    float4   eye;           // xyz world eye, w sea level - eye y
    float4   lod;           // x range0 m, y morph start, z wave extent m, w max prefilter lod
    float4   cascade[3];    // xy uv offset, z 1 / patch m, w texel m
    float4   sun_dir;       // xyz toward the sun, w pre-exposure
    float4   sun_color;     // rgb illuminance (colour x intensity), w IBL intensity
    float4   ambient;       // rgb flat ambient radiance (no IBL), w base roughness
    float4   absorption;    // rgb /m, w subsurface strength
    float4   scattering;    // rgb /m, w foam coverage
    float4   screen;        // xy 1 / extent, zw extent
    float4   flags;         // x screen-space reflections, y IBL valid, z interaction foam, w unused
    float4   jitter;        // xy this frame's jitter (NDC)
    float4   wake;          // xy interaction foam map corner (eye-relative m), z 1 / its size m, w gain
}

[[vk::binding(0)]]  ConstantBuffer<OceanSurfaceFrame> g_frame;
[[vk::binding(1)]]  StructuredBuffer<float4>         g_patches; // xy corner (eye-relative), z cell, w level
[[vk::binding(2)]]  Texture2DArray                   g_displacement;
[[vk::binding(3)]]  Texture2DArray                   g_derivatives;
[[vk::binding(4)]]  Texture2DArray                   g_turbulence;
[[vk::binding(5)]]  SamplerState                     g_ocean_sampler; // repeat, anisotropic
[[vk::binding(6)]]  Texture2D                        g_scene_color;   // opaque HDR (pre-exposed)
[[vk::binding(7)]]  Texture2D                        g_scene_depth;   // opaque depth
[[vk::binding(8)]]  SamplerState                     g_screen_sampler; // clamp, linear
[[vk::binding(9)]]  TextureCube                      g_irradiance;
[[vk::binding(10)]] TextureCube                      g_prefiltered;
[[vk::binding(11)]] SamplerState                     g_ibl_sampler;
[[vk::binding(12)]] ConstantBuffer<MediaFrame>       g_media;
[[vk::binding(13)]] Texture3D                        g_media_ap;
[[vk::binding(14)]] Texture3D                        g_media_fog;
[[vk::binding(15)]] Texture2D                        g_media_transmittance;
[[vk::binding(16)]] TextureCube                      g_media_irradiance;
// R15.2: the radiance cache (zeroed constants without one: covers nothing).
[[vk::binding(17)]] ConstantBuffer<ProbeVolumeConstants> g_gi_volume;
[[vk::binding(18)]] Texture2D                        g_gi_irradiance;
[[vk::binding(19)]] Texture2D                        g_gi_visibility;
[[vk::binding(20)]] Texture2D                        g_gi_probe_data;
[[vk::binding(21)]] Texture2D<float>                 g_wake_foam;     // interaction foam (R16.3)

// The cache's indirect light around `n` at `p` over `fallback` (E / pi).
GiSample gi_at(float3 p, float3 n, float3 view_dir, float3 fallback) {
    ProbeVolumeCache cache;
    cache.c = g_gi_volume;
    cache.irradiance_atlas = g_gi_irradiance;
    cache.visibility_atlas = g_gi_visibility;
    cache.probe_data = g_gi_probe_data;
    cache.linear_clamp = g_screen_sampler;
    cache.history_only = false; // drawn after this frame's blend
    return gi_surface(cache, p, n, view_dir, fallback);
}

static const uint PATCH_VERTS = 17u; // k_ocean_patch_quads + 1
static const float WATER_IOR = 1.333;
static const float WATER_F0 = 0.02; // ((n - 1) / (n + 1))^2

struct VsOut {
    float4 position : SV_Position;
    float3 p_rel;    // displaced, eye-relative (m)
    float2 xz0;      // undisplaced, eye-relative (m): where the textures are read
    float4 prev_clip; // last frame's clip position (camera motion only)
}

struct FsOut {
    float4 color    : SV_Target0;
    float2 velocity : SV_Target1;
}

float2 cascade_uv(float2 xz_rel, uint c) {
    float4 k = g_frame.cascade[c];
    return xz_rel * k.z + k.xy;
}

[shader("vertex")]
VsOut vertex_main() {
    uint vid = vertex_index();
    float4 patch = g_patches[instance_index()];
    uint gx = vid % PATCH_VERTS;
    uint gz = vid / PATCH_VERTS;
    float2 p = patch.xy + float2(float(gx), float(gz)) * patch.z;
    float dy = g_frame.eye.w;
    float d = sqrt(p.x * p.x + dy * dy + p.y * p.y);
    float range = g_frame.lod.x * exp2(patch.w);
    float prev = patch.w < 0.5 ? 0.0 : range * 0.5;
    float start = prev + g_frame.lod.y * (range - prev);
    float k = saturate((d - start) / (range - start));
    p -= float2(float(gx & 1u), float(gz & 1u)) * patch.z * k;
    float spacing = patch.z * (1.0 + k);

    float3 disp = float3(0.0);
    for (uint c = 0u; c < 3u; ++c) {
        float lod = max(log2(spacing / g_frame.cascade[c].w), 0.0);
        disp += g_displacement.SampleLevel(g_ocean_sampler, float3(cascade_uv(p, c), float(c)), lod).xyz;
    }
    VsOut o;
    o.p_rel = float3(p.x + disp.x, dy + disp.y, p.y + disp.z);
    o.xz0 = p;
    o.position = mul(g_frame.view_proj, float4(o.p_rel, 1.0));
    o.prev_clip = mul(g_frame.prev_view_proj, float4(o.p_rel, 1.0));
    return o;
}

// Eye-relative position of the opaque scene at screen uv (depth [0, 1]).
float3 scene_position(float2 uv, float depth) {
    float4 ndc = float4(uv * 2.0 - 1.0, depth, 1.0);
    float4 p = mul(g_frame.inv_view_proj, ndc);
    return p.xyz / p.w;
}

float scene_depth(float2 uv) { return g_scene_depth.SampleLevel(g_screen_sampler, uv, 0.0).r; }

// Screen-space reflection of the opaque scene: a quadratic march along R in
// eye-relative space against the depth copy, refined by bisection. Returns
// the colour (pre-exposed) and its confidence.
float4 trace_reflection(float3 origin, float3 R) {
    const uint STEPS = 24u;
    const float MAX_DIST = 300.0;
    float prev_t = 0.0;
    for (uint i = 1u; i <= STEPS; ++i) {
        float s = float(i) / float(STEPS);
        float t = MAX_DIST * s * s;
        float3 q = origin + R * t;
        float4 clip = mul(g_frame.view_proj, float4(q, 1.0));
        if (clip.w <= 1e-3) break;
        float2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (any(uv < 0.0) || any(uv > 1.0)) break;
        float dist_scene = length(scene_position(uv, scene_depth(uv)));
        float dist_ray = length(q);
        if (dist_ray > dist_scene && dist_ray - dist_scene < max(0.5, 0.08 * t)) {
            // Bisect between the last miss and this hit.
            float lo = prev_t;
            float hi = t;
            for (uint b = 0u; b < 5u; ++b) {
                float mid = 0.5 * (lo + hi);
                float3 m = origin + R * mid;
                float4 mc = mul(g_frame.view_proj, float4(m, 1.0));
                float2 muv = mc.xy / mc.w * 0.5 + 0.5;
                if (length(m) > length(scene_position(muv, scene_depth(muv)))) hi = mid; else lo = mid;
            }
            float4 hc = mul(g_frame.view_proj, float4(origin + R * hi, 1.0));
            float2 huv = hc.xy / hc.w * 0.5 + 0.5;
            float2 edge = saturate(min(huv, 1.0 - huv) * 10.0);
            float conf = edge.x * edge.y * (1.0 - s * s);
            return float4(g_scene_color.SampleLevel(g_screen_sampler, huv, 0.0).rgb, conf);
        }
        prev_t = t;
    }
    return float4(0.0);
}

float value_noise(float2 p) {
    float2 i = floor(p);
    float2 f = p - i;
    float2 u = f * f * (3.0 - 2.0 * f);
    int2 ii = int2(i);
    float a = ocean_unit(ocean_pcg3d(uint3(uint2(ii), 7u)).x);
    float b = ocean_unit(ocean_pcg3d(uint3(uint2(ii + int2(1, 0)), 7u)).x);
    float c = ocean_unit(ocean_pcg3d(uint3(uint2(ii + int2(0, 1)), 7u)).x);
    float d = ocean_unit(ocean_pcg3d(uint3(uint2(ii + int2(1, 1)), 7u)).x);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

// Cosine of the refracted angle inside the water for an incidence cosine.
float refracted_cos(float mu) {
    float s2 = (1.0 - mu * mu) / (WATER_IOR * WATER_IOR);
    return sqrt(max(1.0 - s2, 0.0));
}

[shader("fragment")]
FsOut fragment_main(VsOut input) {
    OceanSurfaceFrame f = g_frame;
    float pre = f.sun_dir.w;

    // ---- cascades at the undisplaced point ----
    float4 der = float4(0.0);
    float var = 0.0;  // slope variance the mips averaged away (LEAN)
    float foam = 0.0;
    float jacobian = 1.0;
    float3 eye_world = f.eye.xyz;
    for (uint c = 0u; c < 3u; ++c) {
        float3 uvw = float3(cascade_uv(input.xz0, c), float(c));
        float4 d = g_derivatives.Sample(g_ocean_sampler, uvw);
        float4 t = g_turbulence.Sample(g_ocean_sampler, uvw);
        der += d;
        var += max(t.z - d.x * d.x, 0.0) + max(t.w - d.y * d.y, 0.0);
        foam += t.x;
        jacobian = min(jacobian, t.y);
    }
    // Slopes of the displaced surface (the choppy map compresses x and z).
    float2 slope = der.xy / max(float2(1.0) + der.zw, float2(0.2));
    float3 N = normalize(float3(-slope.x, 1.0, -slope.y));
    float3 V = normalize(-input.p_rel);
    float3 L = f.sun_dir.xyz;
    float ndotv = max(dot(N, V), 1e-3);
    float base = f.ambient.w;
    float roughness = sqrt(sqrt(max(base * base * base * base + var, 0.0))); // alpha^2 adds variance
    roughness = clamp(roughness, 0.0, 1.0);
    float fresnel = WATER_F0 + (1.0 - WATER_F0) * pow(1.0 - ndotv, 5.0);

    // R15.2: the radiance cache where it covers the water (near shores,
    // piers, hulls): its indirect light replaces the sky's diffuse light on
    // the foam and in the water column, and it normalises the sky's
    // reflection as on every other surface (lib/gi_lookup.slang).
    float3 world = input.p_rel + eye_world;
    float3 up = float3(0.0, 1.0, 0.0);
    GiSample gi_n = gi_at(world, N, -V, f.flags.y > 0.5
        ? decode_ibl(g_irradiance.SampleLevel(g_ibl_sampler, N, 0.0)) * f.sun_color.w
        : f.ambient.rgb);

    // ---- reflection ----
    float3 R = reflect(-V, N);
    R.y = abs(R.y); // never below the horizon: the sea reflects the sky there
    float3 sky = (f.flags.y > 0.5
        ? decode_ibl(g_prefiltered.SampleLevel(g_ibl_sampler, R, roughness * f.lod.w)) * f.sun_color.w
        : f.ambient.rgb) * gi_n.specular;
    float3 reflection = sky * pre;
    if (f.flags.x > 0.5) {
        float4 ssr = trace_reflection(input.p_rel + N * 0.05, R);
        reflection = lerp(reflection, ssr.rgb, ssr.a);
    }
    float3 H = normalize(V + L);
    float ndotl = max(dot(N, L), 0.0);
    float a = pbr_punctual_alpha(roughness);
    float vdoth = saturate(dot(V, H));
    float f_sun = WATER_F0 + (1.0 - WATER_F0) * pow(1.0 - vdoth, 5.0);
    float3 sun = f.sun_color.rgb * pre;
    float3 specular = pbr_d_ggx(max(dot(N, H), 0.0), a) * pbr_v_smith(ndotv, ndotl, a) * f_sun * ndotl * sun;

    // ---- refraction and the water column ----
    float2 uv = input.position.xy * f.screen.xy;
    float surface_dist = length(input.p_rel);
    float3 behind = scene_position(uv, scene_depth(uv));
    float thickness = max(length(behind) - surface_dist, 0.0);
    // Offset by the slope, fading in with the water's depth; fall back to the
    // straight view where the offset lands on something in front of the water.
    float2 offset = slope * 0.05 * saturate(thickness * 0.5) / max(surface_dist * 0.02, 1.0);
    float2 ruv = clamp(uv + offset, float2(0.0), float2(1.0));
    float3 rbehind = scene_position(ruv, scene_depth(ruv));
    if (length(rbehind) < surface_dist) {
        ruv = uv;
        rbehind = behind;
    }
    thickness = max(length(rbehind) - surface_dist, 0.0);
    float3 sigma_a = f.absorption.rgb;
    float3 sigma_s = f.scattering.rgb;
    float3 sigma_t = max(sigma_a + sigma_s, float3(1e-4));
    float3 albedo = sigma_s / sigma_t;
    float3 T = exp(-sigma_t * thickness);
    float3 refracted = g_scene_color.SampleLevel(g_screen_sampler, ruv, 0.0).rgb * T;
    // Single scattering in the slab the view ray crosses: the refracted sun
    // (beam cosine mu_s below the surface) along the refracted view ray
    // (cosine mu_v), isotropic phase (multiple scattering in sea water
    // randomises direction), and the downwelling sky.
    float mu_s = max(refracted_cos(saturate(L.y)), 0.05);
    float mu_v = max(refracted_cos(ndotv), 0.05);
    float sun_in = max(L.y, 0.0) > 0.0 ? 1.0 - (WATER_F0 + (1.0 - WATER_F0) * pow(1.0 - saturate(L.y), 5.0)) : 0.0;
    float path = 1.0 + mu_v / mu_s;
    float3 column = sigma_s / (sigma_t * path) * (1.0 - exp(-sigma_t * thickness * path));
    float3 in_sun = column * sun * sun_in * (1.0 / (4.0 * OCEAN_PI));
    float3 down_sky = gi_at(world, up, -V, f.flags.y > 0.5
        ? decode_ibl(g_irradiance.SampleLevel(g_ibl_sampler, up, 0.0)) * f.sun_color.w
        : f.ambient.rgb).irradiance;
    // The cube holds E / pi; isotropic scattering returns E / (4 pi).
    float3 in_sky = albedo * (1.0 - T) * down_sky * pre * 0.25;
    // Subsurface glow of thin crests facing away from the sun (Atlas).
    float crest = max(input.p_rel.y - f.eye.w, 0.0);
    float glow = f.absorption.w * crest * pow(saturate(dot(L, -V)), 4.0) * pow(0.5 - 0.5 * dot(L, N), 3.0);
    float3 subsurface = glow * albedo * sun;
    float3 water = refracted + in_sun + in_sky + subsurface;

    float3 color = reflection * fresnel + specular + water * (1.0 - fresnel);

    // ---- foam ----
    float breakup = value_noise((input.xz0 + eye_world.xz) * 0.7) * 0.6 +
                    value_noise((input.xz0 + eye_world.xz) * 2.3) * 0.4;
    float coverage = saturate(foam * f.scattering.w * (0.5 + breakup));
    // Surf: where the water thins out over the shore (the opaque scene's
    // depth right behind the surface), broken up the same way.
    float shore = saturate(1.0 - thickness / 1.2) * saturate(f.scattering.w);
    coverage = max(coverage, shore * shore * (0.3 + 0.7 * breakup));
    // White water floating hulls leave (R16.3): the world-space interaction
    // foam map at the displaced surface point, broken up the same way.
    if (f.flags.z > 0.5) {
        float2 wake_uv = (input.p_rel.xz - f.wake.xy) * f.wake.z;
        if (all(wake_uv >= 0.0) && all(wake_uv <= 1.0)) {
            float wake = g_wake_foam.SampleLevel(g_screen_sampler, wake_uv, 0.0);
            coverage = max(coverage, saturate(wake * f.wake.w * (0.55 + 0.9 * breakup)));
        }
    }
    float3 foam_light = (sun * ndotl + gi_n.irradiance * pre * OCEAN_PI) * (0.9 / OCEAN_PI);
    color = lerp(color, foam_light, coverage);

    // ---- media in front (aerial perspective, fog), as every surface ----
    float4 m = media_in_front(g_media, g_media_ap, g_media_fog, g_media_irradiance,
                              g_media_transmittance, g_screen_sampler, uv, input.p_rel + eye_world);
    color = color * m.a + m.rgb;
    FsOut o;
    o.color = float4(hdr_store(color), 1.0);
    float4 clip = mul(f.view_proj, float4(input.p_rel, 1.0));
    o.velocity = surface_velocity(clip, input.prev_clip, f.jitter.xy);
    return o;
}
