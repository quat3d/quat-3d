// lighting.slang — deferred PBR lighting pass (Phase 3 Slice 3.6; PBR in 4.5).
//
// A fullscreen compute pass: reads the GBuffer (albedo, octahedral world normal,
// packed metallic/roughness/occlusion, emission, depth) and shades one directional light
// with a Cook-Torrance microfacet BRDF (GGX NDF, height-correlated Smith
// visibility, Schlick Fresnel) plus a flat ambient term, writing linear HDR
// colour. World position is reconstructed from depth via the inverse view-proj,
// giving the per-pixel view vector specular needs. The material target's alpha is
// the coverage mask (>= 0.5 where geometry was rasterised, 0 for background);
// on geometry it carries the parallax relief's self-shadow toward the sun on
// the 8-bit codes 128..255 (R28, lib/relief_shadow.slang; 255 for every
// surface without relief).
// Point/spot lights are clustered (R10.1): each pixel loops only over the light
// list of the froxel it falls in, built by the light_cull compute pass.
// R12: the sun is shadowed by the cascaded shadow map (lib/csm.slang) times a
// contact-shadow march; GTAO (gtao.slang) occludes the ambient term — bent
// normals for the diffuse irradiance lookup, multi-bounce, and cone-based
// specular occlusion (lib/occlusion.slang). Resource bindings come from
// reflection (no explicit indices); per-frame values are in g_frame.
// R13.1: each pixel's surface passes through the weather's snow layer
// (lib/weather_surface.slang) before it is shaded, and the sun is also
// shadowed by the cloud layer above the point (one bilinear fetch of the
// cloud shadow map, CloudShadowPass), composed with the CSM and contact
// shadows. Without weather neither applies.
// R14.1: wet surfaces and standing water are already in the GBuffer
// (weather_gbuffer.slang wrote them before GTAO and SSR), so this pass applies
// only the snow layer; it reads the share of standing water (g_water) for
// water's reflectance and for its specular occlusion: the water is a plane
// above the ground, so GTAO's cone test (a step for a near-mirror lobe) and
// the depth normal's horizon (which flips at grass-blade silhouettes) give
// way to an occlusion that suits a mirror.
// R21: energy-conserving specular (lib/brdf_energy.slang: Fdez-Aguera
// multiple scattering for the environment, Kulla-Conty compensation for
// punctual lights), horizon occlusion of normal-mapped reflections against
// the geometric normal reconstructed from depth, screen-space reflections
// (SsrPass; they replace the environment's specular radiance where they
// hit) and an HDRI sky (sky mode 3: the HdriEnvironment cube).

import atmosphere;
import clustered_lights;
import csm;
import occlusion;
import octahedral;
import sky;
import pbr; // pbr_punctual_alpha
import hdr; // hdr_store
import weather_surface;
import depth_normal; // world_from_depth_cols, depth_geometric_normal
import cloud_shadow_common;
import brdf_energy;
import diffuse_transmission; // thin-surface translucency (emissive.a)
import shading_model;        // the GBuffer's shading-model ID (R14.2)
import probe_volume; // R15: the radiance cache (indirect diffuse)
import gi_lookup;     // R15.2: its shared lookup (gi_surface)
import relief_shadow; // R28: the relief self-shadow in the material alpha

static const float PI = 3.14159265358979;

// Scales the sky-view LUT's luminance (per-unit sun irradiance) into the
// engine's HDR lighting range.
static const float SKY_LUT_BRIGHTNESS = 8.0;

// Prefiltered specular cubemap mip count - 1 (the highest roughness LOD). Must
// match prefilter_mip_count in ibl_pass.cpp.
static const float PREFILTER_MAX_LOD = 4.0;

// Per-frame values (std140, 480 bytes; LightingConstants in lighting_pass.cpp).
// Matrices are glm columns (applied with mul_cols).
struct LightingConstants {
    float4 inv_view_proj[4]; // clip -> world (jittered), reconstructs positions
    float4 view_proj[4];     // world -> clip (jittered); clip.w = view distance
    float4 camera_pos;       // xyz = world-space camera position, w = sun shadows: 0 off,
                             // 1 CSM, 2 CSM + translucent casters
    float4 direction;        // xyz = direction TO the light (normalised), w = sky mode
    float4 color;            // rgb = colour, w = intensity
    float4 ambient;          // rgb = flat ambient colour, w = IBL intensity
    float4 csm_filter;       // PCF radius, tan(sun size), normal bias, depth bias
    float4 csm_misc;         // x debug cascades, y noise offset (frame), zw depth -> view (A, B)
    float4 contact;          // x intensity (0 = off), y length m, z steps, w thickness m
    float4 ao;               // x GTAO on, y bent normals, z specular occlusion, w multi-bounce
    float4 snow;             // x snow amount, y snowline m, zw unused
    float4 water;            // x g_water bound (R14.1: the weather GBuffer pass ran), yzw unused
    float4 weather_b;        // x cloud shadow map bound, y sky-view LUT view radius (km; R27.4), zw unused
    float4 cloud_shadow_u;   // CloudShadowProjection of g_cloud_shadow
    float4 cloud_shadow_v;
    float4 realism;          // x multiscatter, y horizon occlusion, z reflections bound,
                             // w HDRI sun disc 1 - cos(radius) (0 = none) (R21)
    // R13.2: the rain-occlusion map (g_rain_occlusion), ripples and lightning.
    float4 rain_origin;      // xyz top-plane centre, w half extent m
    float4 rain_u;           // xyz axis, w depth range m
    float4 rain_v;           // xyz axis, w depth bias (map units)
    float4 rain_fall;        // xyz fall direction, w resolution
    float4 rain_misc;        // x map bound, y ripple strength, z ripple time s, w unused
    float4 flash;            // xyz toward the lightning flash, w brightness (0 = none)
    float4 exposure;         // x pre-exposure: every value written to g_hdr is
                             // multiplied by it (R22.2.1, lib photometry);
                             // z 1 / the pre-exposure g_reflections was
                             // traced in
    float4 gi;               // x radiance cache bound (R15), y its intensity
}
ConstantBuffer<LightingConstants> g_frame;

Texture2D                               g_albedo;
Texture2D                               g_normal;
Texture2D                               g_material;
Texture2D                               g_depth;
[format("rgba16f")] RWTexture2D<float4> g_hdr;
Texture2D                               g_clearcoat; // the shading-model target (lib/shading_model.slang)

// Cascaded sun shadows (bound to fallbacks when camera_pos.w < 0.5).
Texture2DArray                g_shadow_map;
// Translucent casters' transmittance (lib/csm.slang; read when camera_pos.w
// > 1.5): rgb = light let through, a = nearest translucent caster depth.
Texture2DArray                g_shadow_transmittance;
SamplerComparisonState        g_shadow_cmp;
SamplerState                  g_point_sampler;
StructuredBuffer<CascadeData> g_cascades;

// GTAO: rgb = world bent normal * 0.5 + 0.5, a = visibility (used when ao.x > 0.5).
Texture2D                     g_ao;

// Split-sum IBL maps (precomputed once in ibl_pass.cpp): diffuse irradiance cube,
// prefiltered specular cube (roughness -> mip), and the BRDF integration LUT.
TextureCube  g_irradiance;
TextureCube  g_prefiltered;
Texture2D    g_brdf_lut;
SamplerState g_ibl_sampler;
// Atmosphere LUTs (Phase 11.1; bound to fallbacks when direction.w < 2).
Texture2D    g_skyview;
Texture2D    g_transmittance_lut;
// Clustered lights (light_cull.slang output; dims.w = 0 when there are none).
ConstantBuffer<ClusterParams> g_cluster_params;
StructuredBuffer<GpuLight>    g_lights;
StructuredBuffer<uint2>       g_cluster_grid;    // offset, count
StructuredBuffer<uint>        g_cluster_indices;
// Cloud shadow map (CloudShadowPass; sampled when weather_b.x > 0.5).
Texture2D                     g_cloud_shadow;
Texture2D                     g_emissive; // GBuffer emission: rgb emitted radiance (A6), a diffuse transmission
// R21: screen-space reflections (SsrPass; rgb radiance, a weight; read when
// realism.z > 0.5) and the HDRI environment cube (sky mode 3 background).
Texture2D                     g_reflections;
TextureCube                   g_environment;
// R13.2: rain-occlusion map depth (RainOcclusionPass; read when rain_misc.x > 0.5).
Texture2D<float>              g_rain_occlusion;
// R15: the radiance cache's probe volume (read when gi.x > 0.5; sampled
// with g_ibl_sampler, bilinear inside the atlas tiles' borders).
ConstantBuffer<ProbeVolumeConstants> g_gi_volume;
Texture2D                     g_gi_irradiance;
Texture2D                     g_gi_visibility;
Texture2D                     g_gi_probe_data;
// R14.1: the share of standing water (WeatherGBufferPass; read when water.x > 0.5).
Texture2D                     g_water;

// Lightning: the lit cloud deck's light at full flash (HDR units, bluish).
static const float3 FLASH_LIGHT = float3(2.2, 2.4, 3.0);

// Schlick Fresnel with a roughness term, for the ambient/environment specular
// (the view-independent IBL term, unlike the per-light f_schlick).
float3 fresnel_schlick_roughness(float ndotv, float3 f0, float roughness) {
    float3 fmax = max(float3(1.0 - roughness, 1.0 - roughness, 1.0 - roughness), f0);
    return f0 + (fmax - f0) * pow(saturate(1.0 - ndotv), 5.0);
}

// Image-based ambient: diffuse irradiance + prefiltered specular reflection,
// combined through the split-sum BRDF LUT (`dfg` at NdotV, roughness).
// Replaces the flat constant ambient. `irradiance` is the diffuse irradiance
// (E / pi) around the lookup direction (the GTAO bent normal when available)
// and `back_irradiance` the one behind the surface, E(-N); both arrive
// scaled (IBL intensity, or the radiance cache's indirect light, R15).
// `scale` (the IBL intensity) scales the environment's specular radiance.
// The occlusion terms apply per lobe. R21: the multiple-scattering lobe and
// the energy left to diffuse follow lib/brdf_energy.slang, and `reflection`
// (screen-space hits: rgb radiance, a weight) replaces the occluded
// environment radiance.
// `transmission` (KHR_materials_diffuse_transmission) is the share of the
// diffuse lobe that leaves through the back face: that share is lit by
// `back_irradiance`, the rest by `irradiance` — the same split as the
// punctual lights (surface_brdf + diffuse_transmission). The specular lobes
// are one-sided.
float3 ibl_ambient(float3 N, float3 V, float3 albedo, float metallic, float roughness,
                   float dielectric_f0, float3 diffuse_occlusion, float specular_occlusion,
                   float2 dfg, float4 reflection, float transmission, float3 irradiance,
                   float3 back_irradiance, float scale) {
    float ndotv = max(dot(N, V), 1e-4);
    float3 f0 = lerp(float3(dielectric_f0), albedo, metallic);
    float3 F = fresnel_schlick_roughness(ndotv, f0, roughness);
    IblEnergy e = ibl_energy(f0, F, dfg, albedo * (1.0 - metallic), g_frame.realism.x > 0.5);

    float3 diffuse_irradiance = irradiance;
    if (transmission > 0.0) {
        diffuse_irradiance = lerp(irradiance, back_irradiance, transmission);
    }
    float3 R = reflect(-V, N);
    float3 prefiltered =
        decode_ibl(g_prefiltered.SampleLevel(g_ibl_sampler, R, roughness * PREFILTER_MAX_LOD));
    float3 radiance = lerp(prefiltered * specular_occlusion,
                           reflection.rgb * g_frame.exposure.z, reflection.a) * scale;
    return e.single * radiance +
           (e.multi * irradiance + e.diffuse * diffuse_irradiance) * diffuse_occlusion;
}

// R15: the radiance cache at a point (lib/gi_lookup.slang, shared with the
// forward passes). `irradiance` is its indirect diffuse light around `n` at
// `world_pos` (rgb E / pi, times the cache's intensity) blended over
// `fallback` (the IBL irradiance or the flat ambient) by its coverage;
// `specular` scales the environment's prefiltered radiance there (Lazarov
// 2013's environment-map normalisation; see gi_surface).
GiSample gi_sample(float3 world_pos, float3 n, float3 view_dir, float3 fallback) {
    if (g_frame.gi.x < 0.5) {
        GiSample s;
        s.irradiance = fallback;
        s.specular = 1.0;
        return s;
    }
    ProbeVolumeCache cache;
    cache.c = g_gi_volume;
    cache.irradiance_atlas = g_gi_irradiance;
    cache.visibility_atlas = g_gi_visibility;
    cache.probe_data = g_gi_probe_data;
    cache.linear_clamp = g_ibl_sampler;
    cache.history_only = false; // read after this frame's blend
    return gi_surface(cache, world_pos, n, view_dir, fallback);
}

float3 gi_irradiance(float3 world_pos, float3 n, float3 view_dir, float3 fallback) {
    return gi_sample(world_pos, n, view_dir, fallback).irradiance;
}

// World position of a pixel from its depth (lib/depth_normal.slang).
float3 world_from_depth(int2 coord, uint width, uint height, float depth) {
    return world_from_depth_cols(g_frame.inv_view_proj, coord, uint2(width, height), depth);
}

// R21: the geometric (unperturbed) normal from the depth buffer, for horizon
// occlusion (lib/depth_normal.slang). Falls back to `shading_n`.
float3 geometric_normal(int2 coord, uint width, uint height, float depth, float3 p, float3 v,
                        float3 shading_n) {
    return depth_geometric_normal(g_depth, g_frame.inv_view_proj, coord, uint2(width, height),
                                  depth, p, v, shading_n);
}

// GGX / Trowbridge-Reitz normal distribution. `a` = roughness^2.
float d_ggx(float ndoth, float a) {
    float a2 = a * a;
    float d = ndoth * ndoth * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

// Height-correlated Smith visibility (already folds in 1 / (4·NdotV·NdotL)).
float v_smith(float ndotv, float ndotl, float a) {
    float a2 = a * a;
    float gv = ndotl * sqrt(ndotv * ndotv * (1.0 - a2) + a2);
    float gl = ndotv * sqrt(ndotl * ndotl * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}

float3 f_schlick(float vdoth, float3 f0) {
    return f0 + (1.0 - f0) * pow(1.0 - vdoth, 5.0);
}

// Cook-Torrance response for one light direction L (unit), without the light's
// radiance — returns (diffuse + specular) * NdotL. `dielectric_f0` is the
// non-metal reflectance (0.04; still water 0.02). `energy` scales the
// specular lobe (R21 multiple-scattering compensation; 1 = single scatter).
float3 surface_brdf(float3 N, float3 V, float3 L, float3 albedo, float metallic, float roughness,
                    float dielectric_f0, float3 energy, float transmission) {
    float3 h = normalize(V + L);
    float ndotl = max(dot(N, L), 0.0);
    float ndotv = max(dot(N, V), 1e-4);
    float ndoth = max(dot(N, h), 0.0);
    float vdoth = max(dot(V, h), 0.0);

    float  a  = pbr_punctual_alpha(roughness); // finite highlight (issue #45)
    float3 f0 = lerp(float3(dielectric_f0), albedo, metallic);

    float  D   = d_ggx(ndoth, a);
    float  Vis = v_smith(ndotv, ndotl, a);
    float3 F   = f_schlick(vdoth, f0);

    float3 spec    = D * Vis * F * energy;
    float3 kd      = (1.0 - F) * (1.0 - metallic);
    // KHR_materials_diffuse_transmission: the transmitted share of the
    // diffuse lobe leaves through the back face (diffuse_transmission()).
    float3 diffuse = kd * albedo * (1.0 - transmission) / PI;
    return (diffuse + spec) * ndotl;
}

// KHR_materials_clearcoat: a second dielectric specular lobe (f0 = 0.04) on top
// of the base material, layered per the glTF spec —
//   coated = base * (1 - cc * Fc) + cc * f_clearcoat
// where Fc is the coat's Schlick fresnel. The coat shares the base normal (coat
// normal maps are not yet supported).

// Coat fresnel used both to weight the coat lobe and attenuate the base layer.
float coat_fresnel(float cosine) {
    return 0.04 + 0.96 * pow(saturate(1.0 - cosine), 5.0);
}

// Punctual-light coat response: layered (base, coat) for one light direction.
float3 layer_clearcoat_direct(float3 base, float3 N, float3 V, float3 L, float cc, float ccr) {
    if (cc <= 0.0) return base;
    float3 h = normalize(V + L);
    float ndotl = max(dot(N, L), 0.0);
    float ndotv = max(dot(N, V), 1e-4);
    float ndoth = max(dot(N, h), 0.0);
    float vdoth = max(dot(V, h), 0.0);
    float ac = pbr_punctual_alpha(ccr);
    float coat = d_ggx(ndoth, ac) * v_smith(ndotv, ndotl, ac) * coat_fresnel(vdoth) * ndotl;
    return base * (1.0 - cc * coat_fresnel(ndotv)) + cc * coat;
}

// Environment coat response: prefiltered reflection at the coat roughness,
// split-sum with the coat f0 and scaled by `scale` (the IBL intensity),
// layered over the base IBL.
float3 layer_clearcoat_ibl(float3 base, float3 N, float3 V, float cc, float ccr, float scale) {
    if (cc <= 0.0) return base;
    float ndotv = max(dot(N, V), 1e-4);
    float3 R = reflect(-V, N);
    float3 prefiltered =
        decode_ibl(g_prefiltered.SampleLevel(g_ibl_sampler, R, ccr * PREFILTER_MAX_LOD));
    float2 brdf = g_brdf_lut.SampleLevel(g_ibl_sampler, float2(ndotv, ccr), 0.0).rg;
    float3 coat = prefiltered * (0.04 * brdf.x + brdf.y) * scale;
    return base * (1.0 - cc * coat_fresnel(ndotv)) + cc * coat;
}

// The sun's visibility at `world_pos` (rgb: coloured by translucent
// casters): cascaded shadow map times the translucent casters' transmittance
// times the contact-shadow march. `cascade` receives the cascade used (debug
// view).
float3 sun_visibility(int2 coord, uint2 size, float3 world_pos, float3 n, float3 ldir,
                      out uint cascade) {
    float noise = interleaved_gradient_noise(float2(coord) + g_frame.csm_misc.y);
    float4 clip = mul_cols(g_frame.view_proj, float4(world_pos, 1.0));
    // Translucent casters' tint filtered with the same kernel (mode 2).
    float3 vis = csm_sun_visibility(g_cascades[0], g_shadow_map, g_shadow_cmp, g_point_sampler,
                                    g_shadow_transmittance, g_frame.camera_pos.w,
                                    g_frame.csm_filter, world_pos, n, ldir, clip.w, noise,
                                    cascade);
    if (g_frame.contact.x > 0.0 && any(vis > 0.0) && dot(n, ldir) > 0.0) {
        // Start just off the surface so the march does not re-hit its own pixel.
        float3 start = world_pos + n * (clip.w * 0.002);
        float4 clip0 = mul_cols(g_frame.view_proj, float4(start, 1.0));
        float4 clip1 =
            mul_cols(g_frame.view_proj, float4(start + ldir * g_frame.contact.y, 1.0));
        float hit = contact_shadow(g_depth, g_point_sampler, size, clip0, clip1,
                                   g_frame.csm_misc.zw, uint(g_frame.contact.z),
                                   g_frame.contact.w, noise);
        vis *= lerp(1.0, hit, g_frame.contact.x);
    }
    return vis;
}

// The sun reaching a crown-shell point lit from behind through its crown
// (R14.2): csm_transmittance at the canopy extinction `sigma` (1/m), times
// the cloud shadows (no contact shadows: the screen-space march would hit
// the crown the light is meant to pass through). 1 without sun shadows.
float3 sun_canopy_transmittance(int2 coord, float3 world_pos, float3 n, float3 ldir,
                                float sigma) {
    float tr = 1.0;
    if (g_frame.camera_pos.w > 0.5) {
        float4 clip = mul_cols(g_frame.view_proj, float4(world_pos, 1.0));
        CsmFilter f;
        f.pcf_radius = g_frame.csm_filter.x;
        f.light_tan = g_frame.csm_filter.y;
        f.normal_bias = g_frame.csm_filter.z;
        f.depth_bias = g_frame.csm_filter.w;
        float noise = interleaved_gradient_noise(float2(coord) + g_frame.csm_misc.y);
        tr = csm_transmittance(g_cascades[0], g_shadow_map, g_point_sampler, world_pos, n, ldir,
                               clip.w, f, noise, sigma);
    }
    if (g_frame.weather_b.x > 0.5 && tr > 0.0) {
        CloudShadowProjection csp;
        csp.u_axis = g_frame.cloud_shadow_u;
        csp.v_axis = g_frame.cloud_shadow_v;
        tr *= cloud_shadow_sample(g_cloud_shadow, g_ibl_sampler, csp, world_pos);
    }
    return float3(tr, tr, tr);
}

// Light through a thin surface from behind, by shading model (R14.2): the
// foliage lobe (wrap + forward scatter) or KHR diffuse transmission.
float3 thin_transmission(float3 n, float3 v, float3 l, float3 albedo, float t, bool foliage,
                         FoliageLobe lobe) {
    if (foliage) return foliage_transmission(n, v, l, albedo, t, lobe.g, lobe.wrap);
    return diffuse_transmission(n, v, l, albedo, t);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint width = 0;
    uint height = 0;
    g_hdr.GetDimensions(width, height);
    if (tid.x >= width || tid.y >= height) {
        return;
    }
    int2 coord = int2(tid.xy);

    float4 mat = g_material.Load(int3(coord, 0));
    // Background: the sky, by g_frame.direction.w: 0 off, 1 procedural,
    // 2 atmosphere LUT, 3 HDRI environment (R21).
    if (mat.a < 0.5) {
        float3 bg = float3(0.0, 0.0, 0.0);
        if (g_frame.direction.w > 0.5) {
            float bg_depth = g_depth.Load(int3(coord, 0)).r;
            float3 far_pos = world_from_depth(coord, width, height, bg_depth);
            float3 ray = normalize(far_pos - g_frame.camera_pos.xyz);
            float3 sun = normalize(g_frame.direction.xyz);
            if (g_frame.direction.w > 2.5) {
                // R21: HDRI environment (rotation and intensity baked in).
                bg = g_environment.SampleLevel(g_ibl_sampler, ray, 0.0).rgb;
                // Its sun was clamped out of the maps into the directional
                // light; draw it back as a disc carrying that irradiance
                // (E / solid angle), so the sky and screen-space reflections
                // show the sun the scene is lit by.
                // 1 - cos of the angle to the sun comes from the chord,
                // |ray - sun|^2 / 2, which keeps its precision where
                // 1 - dot(ray, sun) cancels in fp32 (a 0.27 deg disc is
                // ~1e-5 below 1).
                float disc_one_minus_cos = g_frame.realism.w; // 2 sin^2(r/2), from the CPU
                if (disc_one_minus_cos > 0.0) {
                    float3 chord = ray - sun;
                    float t = 1.0 - 0.5 * dot(chord, chord) / disc_one_minus_cos;
                    float disc = smoothstep(0.0, 0.25, t); // antialiased rim
                    bg += g_frame.color.rgb * g_frame.color.w * disc /
                          (2.0 * PI * disc_one_minus_cos);
                }
            } else if (g_frame.direction.w > 1.5) {
                // Physically-based sky: atmosphere from the sky-view LUT and
                // the analytic sun disc tinted by the transmittance. The
                // volumetric clouds (R13.4) are composited over it afterwards
                // by the atmospherics pass, which also dims the disc behind
                // them.
                bg = sample_skyview(g_skyview, g_ibl_sampler, ray, sun, g_frame.weather_b.y).rgb *
                     SKY_LUT_BRIGHTNESS;
                float cos_sun = dot(ray, sun);
                if (cos_sun > 0.9998) {
                    float3 sun_trans = sun_transmittance_above_ground(
                        g_transmittance_lut, g_ibl_sampler, ATMOS_VIEW_HEIGHT, sun.y);
                    bg += sun_trans * 80.0 * smoothstep(0.9998, 0.99995, cos_sun);
                }
            } else {
                bg = sky(ray, sun);
            }
            // R13.2: a lightning flash lights the cloud deck from inside,
            // brightest toward the flash.
            if (g_frame.flash.w > 0.0) {
                float toward = pow(saturate(dot(ray, g_frame.flash.xyz)), 6.0);
                bg += FLASH_LIGHT * g_frame.flash.w * (0.25 + 1.5 * toward) * saturate(ray.y * 4.0 + 0.2);
            }
        }
        g_hdr[coord] = float4(hdr_store(bg * g_frame.exposure.x), 1.0);
        return;
    }

    float4 albedo = g_albedo.Load(int3(coord, 0));
    float2 enc    = g_normal.Load(int3(coord, 0)).xy;
    float  depth  = g_depth.Load(int3(coord, 0)).r;

    float occlusion = mat.b;
    // GBuffer emissive: rgb emitted radiance, a = diffuse transmission
    // (KHR_materials_diffuse_transmission; 0 for opaque surfaces).
    const float4 emission = g_emissive.Load(int3(coord, 0));
    // The shading-model target (lib/shading_model.slang): rg the clearcoat,
    // or (R14.2) foliage's back-lighting lobe and canopy extinction.
    const float4 model = g_clearcoat.Load(int3(coord, 0));
    float  cc       = model.r;
    float  ccr      = max(model.g, 0.03); // floor keeps the smooth-coat GGX finite
    const bool foliage = shading_model_decode(model) == SHADING_MODEL_FOLIAGE;
    FoliageLobe lobe = foliage_lobe_unpack(model);
    // Crown shells: the canopy's extinction (0 = thin leaves).
    const float canopy = foliage ? lobe.sigma : 0.0;
    if (foliage) {
        cc = 0.0;
        ccr = 0.03;
    }

    float3 world_pos = world_from_depth(coord, width, height, depth);
    float3 v = normalize(g_frame.camera_pos.xyz - world_pos);

    // Weather layers over the GBuffer surface (R13.1): the wet layer is
    // already in the GBuffer (R14.1, weather_gbuffer.slang); snow lies over it.
    ShadingSurface surface;
    surface.albedo = albedo.rgb;
    surface.normal = oct_decode(enc);
    surface.metallic = mat.r;
    surface.roughness = mat.g;
    surface.dielectric_f0 = 0.04;
    surface.transmission = saturate(emission.a);
    surface.hidden = 0.0;
    surface.hidden_lift = 0.0;
    surface.snow = 0.0;
    surface.water = g_frame.water.x > 0.5 ? g_water.Load(int3(coord, 0)).r : 0.0;
    // Still water's dielectric reflectance (the GBuffer has no f0 channel).
    surface.dielectric_f0 = lerp(surface.dielectric_f0, WATER_F0, surface.water);
    // R13.2: under cover in the rain-occlusion map the surface stays bare (a
    // porch, the ground under a tree).
    float exposure = 1.0;
    if (g_frame.rain_misc.x > 0.5) {
        exposure = rain_exposure(g_rain_occlusion, g_frame.rain_origin, g_frame.rain_u,
                                 g_frame.rain_v, g_frame.rain_fall, world_pos, surface.normal);
    }
    // #669: the snow's share of the fall reaching the point is judged at the
    // top of the snowpack (0.6 of its depth above the surface, where the snow
    // surface lies), not at the buried geometry: a 3 cm step in 22 cm of snow
    // is no cover, and judged at its own height the filter read the step's
    // top as a roof and drew a dark line along every kerb.
    float snow_exposure = exposure;
    if (g_frame.rain_misc.x > 0.5 && g_frame.snow.x > 0.0) {
        snow_exposure = rain_exposure(g_rain_occlusion, g_frame.rain_origin, g_frame.rain_u,
                                      g_frame.rain_v, g_frame.rain_fall,
                                      world_pos + float3(0.0, 1.0, 0.0) * (0.6 * g_frame.snow.x * SNOW_DEPTH_M),
                                      surface.normal);
    }
    SnowLayer snow;
    snow.amount = g_frame.snow.x * snow_exposure;
    snow.snowline = g_frame.snow.y;
    snow.bed_height = NO_SNOW_BED;
    snow.burial = 0.0;
    snow.open = snow_exposure;
    snow.geometric_normal = surface.normal;
    if (snow.amount > 0.0) {
        // #669: snow fills the normal map's relief toward the depth buffer's
        // geometric normal, where the two agree (not across a silhouette).
        float3 ng = geometric_normal(coord, width, height, depth, world_pos, v, surface.normal);
        snow.geometric_normal = dot(ng, surface.normal) > 0.7 ? ng : surface.normal;
    }
    if (g_frame.rain_misc.x > 0.5 && snow.amount > 0.0) {
        snow.bed_height = snow_bed_height(g_rain_occlusion, g_frame.rain_origin, g_frame.rain_u,
                                          g_frame.rain_v, g_frame.rain_fall, world_pos,
                                          surface.normal);
        snow.burial = snow_bed_burial(g_rain_occlusion, g_frame.rain_origin, g_frame.rain_u,
                                      g_frame.rain_v, g_frame.rain_fall, world_pos,
                                      surface.normal, snow.amount * SNOW_DEPTH_M);
    }
    apply_surface_layer(snow, surface, world_pos);
    float3 n = surface.normal;
    float3 base_color = surface.albedo;
    float metallic = surface.metallic;
    float roughness = surface.roughness;
    // After the snow: a snow-covered thin surface lets no light through.
    const float transmission = surface.transmission;
    float f0 = surface.dielectric_f0;

    // Directional light (shadowed). With the atmosphere active, the sun's
    // light is tinted by its transmittance through the air mass — low sun
    // reddens the direct lighting, matching the LUT sky.
    float3 ldir   = normalize(g_frame.direction.xyz);
    float3 sun_radiance = g_frame.color.rgb * g_frame.color.w;
    if (g_frame.direction.w > 1.5 && g_frame.direction.w < 2.5) {
        sun_radiance *= sun_transmittance_above_ground(g_transmittance_lut, g_ibl_sampler,
                                                       ATMOS_VIEW_HEIGHT, ldir.y);
    }
    // R21: the split-sum DFG at this pixel drives the multiple-scattering
    // energy of both the punctual lights and the environment (only with real
    // IBL maps bound: the fallback LUT is black, so realism.x is 0 then).
    float  ndotv  = max(dot(n, v), 1e-4);
    float2 dfg    = g_brdf_lut.SampleLevel(g_ibl_sampler, float2(ndotv, roughness), 0.0).rg;
    // After the weather layers: wet / snowy roughness and f0 are the shaded ones.
    float3 energy = punctual_energy_compensation(lerp(float3(f0), base_color, metallic), dfg,
                                                 g_frame.realism.x > 0.5);
    uint   cascade = CSM_MAX_CASCADES;
    // A thin surface lit from behind is shadowed on its lit (back) side: bias
    // the shadow lookup and the contact march along -n there, or the CSM
    // normal offset would push the lookup behind the surface's own depth and a
    // shadow-casting leaf would shadow itself. The front reflection is 0 then,
    // so one lookup serves both terms.
    const float3 n_shadow = (transmission > 0.0 && dot(n, ldir) < 0.0) ? -n : n;
    // R13.2: where snow buries the geometry, the lit surface is the snow's,
    // `hidden_lift` above it: geometry buried under it (a step's top beside
    // its riser) casts no shadow on it.
    const float3 shadow_pos =
        world_pos + float3(0.0, 1.0, 0.0) * (surface.hidden_lift * surface.hidden);
    float3 shadow =
        sun_visibility(coord, uint2(width, height), shadow_pos, n_shadow, ldir, cascade);
    // R28: the relief's own soft self-shadow (parallax occlusion), finer than
    // the cascades resolve. Exactly 1 without relief (a = 1, code 255).
    // Where the cascade does resolve the relief (its casters draw it), the
    // cascade already holds the same occluders: the soft term fades out there
    // (#459, relief_shadow_weight), and is kept whole, bit for bit, where it
    // does not.
    const float relief_weight =
        cascade < CSM_MAX_CASCADES
            ? relief_shadow_weight(relief_depth_decode(albedo.a), dot(n, ldir),
                                   g_cascades[0].texel_world[cascade], g_frame.csm_filter.x)
            : 1.0;
    shadow *= relief_self_shadow(relief_shadow_decode(mat.a), relief_weight);
    if (g_frame.weather_b.x > 0.5 && max(shadow.r, max(shadow.g, shadow.b)) > 0.0) {
        // Cloud shadows: the sun through the cloud layer above this point
        // (grey: composes with the coloured transmissive-caster shadow).
        CloudShadowProjection csp;
        csp.u_axis = g_frame.cloud_shadow_u;
        csp.v_axis = g_frame.cloud_shadow_v;
        shadow *= cloud_shadow_sample(g_cloud_shadow, g_ibl_sampler, csp, world_pos);
    }
    float3 sun    = surface_brdf(n, v, ldir, base_color, metallic, roughness, f0, energy,
                                 transmission);
    float3 color  = layer_clearcoat_direct(sun, n, v, ldir, cc, ccr) * sun_radiance * shadow;
    if (surface.snow > 0.0) {
        // #669: snow's diffuse lobe is a wrap diffuse (light scattered inside
        // the pack reaches past the terminator; energy normalised, so only
        // the shape changes), plus the sparkle of ice facets in the sun.
        float ndl = dot(n, ldir);
        float3 wrap = base_color * (1.0 - metallic) * 0.31830988618 *
                      (wrap_diffuse(ndl, SNOW_WRAP) - max(ndl, 0.0));
        float pixel_m = length(world_from_depth(int2(coord.x, coord.y + 1), width, height, depth) -
                               world_pos);
        float sparkle = snow_sparkle(world_pos, n, v, ldir, pixel_m);
        color += (wrap + sparkle) * surface.snow * sun_radiance * shadow;
    }
    // Thin surfaces lit from behind: the same visibility, except crown
    // shells (foliage with a canopy extinction), whose casters toward the
    // sun are their own crown: a leaf there is lit through it, attenuated by
    // the thickness the shadow map holds (Beer-Lambert, csm_transmittance),
    // not cut off by the crown's sun side.
    float3 through = shadow;
    if (canopy > 0.0 && transmission > 0.0 && dot(n, ldir) < 0.0) {
        through = sun_canopy_transmittance(coord, shadow_pos, n_shadow, ldir, canopy);
    }
    color += thin_transmission(n, v, ldir, base_color * (1.0 - metallic), transmission, foliage,
                               lobe) *
             sun_radiance * through;

    // Clustered point/spot lights (no shadows): only this pixel's froxel list.
    if (g_cluster_params.dims.w > 0) {
        uint2 range = g_cluster_grid[cluster_index_of_world(g_cluster_params, world_pos)];
        for (uint k = 0; k < range.y; ++k) {
            GpuLight light = g_lights[g_cluster_indices[range.x + k]];
            float3 lp;
            float3 radiance;
            if (!light_incident(light, world_pos, lp, radiance)) {
                continue;
            }
            float3 base = surface_brdf(n, v, lp, base_color, metallic, roughness, f0, energy,
                                       transmission);
            color += layer_clearcoat_direct(base, n, v, lp, cc, ccr) * radiance;
            color += thin_transmission(n, v, lp, base_color * (1.0 - metallic), transmission,
                                       foliage, lobe) *
                     radiance;
        }
    }

    // Ambient: image-based lighting when the environment is enabled (same flag as
    // the sky background, since the IBL reflects that sky), else a flat constant.
    // GTAO combines with the material's baked occlusion (the darker wins);
    // without it the material occlusion applies to both lobes as before.
    float3 diffuse_n = n;
    float3 diffuse_occ = float3(occlusion, occlusion, occlusion);
    float  specular_occ = occlusion;
    if (g_frame.ao.x > 0.5) {
        float4 ao = g_ao.Load(int3(coord, 0));
        float visibility = min(ao.a, occlusion);
        float3 bent = g_frame.ao.y > 0.5 ? normalize(ao.rgb * 2.0 - 1.0) : n;
        // R13.2: where snow buries the geometry, the snow surface's normal
        // (GTAO bent its geometry's, e.g. a riser's).
        bent = normalize(lerp(bent, n, surface.hidden));
        diffuse_n = bent;
        diffuse_occ = g_frame.ao.w > 0.5 ? gtao_multi_bounce(visibility, base_color)
                                         : float3(visibility, visibility, visibility);
        specular_occ = visibility;
        if (g_frame.ao.z > 0.5) {
            float3 r = reflect(-v, n);
            float cone = gtao_specular_occlusion(bent, ao.a, r, roughness);
            // R14.1: on standing water the cone test degenerates: at roughness
            // 0.03 the lobe is a ~4 degree cone and the result steps between
            // 0 and 1 on ordinary GTAO noise at grazing reflections (black
            // speckles). Water takes the visibility-based specular occlusion
            // of Lagarde & de Rousiers instead; its on-screen occluders come
            // from the screen-space reflections.
            float water_so = specular_occlusion_from_visibility(ndotv, ao.a, roughness);
            specular_occ = min(occlusion, lerp(cone, water_so, surface.water));
        }
    }
    if (g_frame.direction.w > 0.5) {
        if (g_frame.realism.y > 0.5) {
            float3 ng = geometric_normal(coord, width, height, depth, world_pos, v, n);
            // R13.2: the snow surface's; R14.1: the water plane's, not the
            // ground's or a grass blade's silhouette under it.
            ng = normalize(lerp(ng, n, max(surface.hidden, surface.water)));
            specular_occ *= horizon_occlusion(reflect(-v, n), ng);
        }
        float4 reflection = g_frame.realism.z > 0.5 ? g_reflections.Load(int3(coord, 0))
                                                    : float4(0.0, 0.0, 0.0, 0.0);
        // Diffuse irradiance: the IBL cube's, or (R15) the radiance cache's
        // indirect light where it covers this point. GTAO's occlusion still
        // multiplies it (diffuse_occ): the probes resolve occlusion at their
        // spacing, GTAO the contact-scale occlusion below it, so the two
        // overlap only in the GTAO radius's outer part.
        // The environment's specular is normalised by the cache where it
        // covers this point (gi_sample); screen-space hits are not.
        float scale = g_frame.ambient.w;
        GiSample gi = gi_sample(
            world_pos, diffuse_n, -v,
            decode_ibl(g_irradiance.SampleLevel(g_ibl_sampler, diffuse_n, 0.0)) * scale);
        float3 irradiance = gi.irradiance;
        specular_occ *= gi.specular;
        float3 back_irradiance = float3(0.0, 0.0, 0.0);
        if (transmission > 0.0) {
            back_irradiance = gi_irradiance(
                world_pos, -n, -v, decode_ibl(g_irradiance.SampleLevel(g_ibl_sampler, -n, 0.0)) * scale);
        }
        float3 ambient = ibl_ambient(n, v, base_color, metallic, roughness, f0, diffuse_occ,
                                     specular_occ, dfg, reflection, transmission, irradiance,
                                     back_irradiance, scale);
        color += layer_clearcoat_ibl(ambient, n, v, cc, ccr, scale * gi.specular);
    } else {
        // Uniform ambient: the transmitted share sees the same light from
        // behind as the reflected share from the front, so no split (R15:
        // the radiance cache's indirect light where it covers this point).
        color += gi_irradiance(world_pos, diffuse_n, -v, g_frame.ambient.rgb) * base_color *
                 diffuse_occ;
    }
    // R13.2: a lightning flash — the lit cloud deck above (an ambient boost,
    // weaker under cover) and its light from the flash's direction.
    if (g_frame.flash.w > 0.0) {
        float sky_open = lerp(0.35, 1.0, exposure) * (0.6 + 0.4 * saturate(n.y));
        float3 deck = FLASH_LIGHT * g_frame.flash.w;
        color += base_color * (1.0 - metallic) * diffuse_occ * deck * sky_open * 0.5;
        // The flash's direct light, like the punctual lights: the reflected
        // share plus, on a thin surface lit from behind, the transmitted one.
        float3 flash_l = g_frame.flash.xyz;
        color += (surface_brdf(n, v, flash_l, base_color, metallic, roughness, f0, energy,
                               transmission) +
                  thin_transmission(n, v, flash_l, base_color * (1.0 - metallic),
                                    transmission, foliage, lobe)) *
                 deck * exposure;
    }
    if (g_frame.csm_misc.x > 0.5) {
        color *= csm_debug_color(cascade);
    }
    color += emission.rgb; // self-emission, unlit (after AO and the debug tint)
    g_hdr[coord] = float4(hdr_store(color * g_frame.exposure.x), 1.0);
}
