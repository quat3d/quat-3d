// transparent_shading.slang — forward alpha-blend + glass transmission
// (Phase 7), shared by the transparent pass's two programs: transparent.slang
// (no decals) and transparent_decals.slang (R24.2 clustered decals, for
// devices with non-uniform texture-array indexing). The decals reach the
// surface through IForwardDecals (lib/forward_decal.slang) before lighting.
//
// Blends over the deferred HDR. Plain BLEND materials use SRC_ALPHA blending.
// Transmission materials (KHR_materials_transmission + _volume + _ior) refract
// the view ray through the medium: the exit point is projected back to screen
// space and the opaque scene colour is sampled from a pre-blurred mip chain
// (mip = f(roughness, ior)), tinted by Beer-Lambert volume attenuation, and
// combined with split-sum IBL reflection + the sun's specular highlight.
// Both paths are also lit by the clustered point/spot lights (R10.1): each
// fragment loops only over its froxel's list from the light_cull pass.
// The material, scene-colour snapshot, IBL maps, clustered lights, media and
// radiance cache share set 0; TransparentPass takes every slot from
// reflection by name (#435), so none is written here.
// The frame's participating media (lib/media.slang; R27.4) go in
// front of every surface, as the composite put them in front of the opaque
// image: blended surfaces take L T + S, glass only on the light it does not
// transmit (the background it refracts is already hazed).
// R15.2: where the radiance cache covers a surface, its indirect
// diffuse light replaces the IBL / flat ambient and normalises the glass's
// environment reflection, as in the deferred pass (lib/gi_lookup.slang).

import instancing;
import demote;
import material; // PbrMaterialParams, MATERIAL_* flags, material_transform_uv
import clustered_lights;
import pbr;
import hdr;
import diffuse_transmission; // thin-surface translucency (KHR_materials_diffuse_transmission)
import media;
import probe_volume;
import gi_lookup;
import forward_decal; // R24.2
import csm; // issue #487: the sun's cascaded shadow map
import post_common; // interleaved_gradient_noise (the filter's rotation)

// Prefiltered specular cubemap mip count - 1. Must match ibl_pass.cpp.
static const float PREFILTER_MAX_LOD = 4.0;

// Mirrors engine::renderer::TransparentPushConstants (176 bytes). Each
// back-to-front sorted object is a single-instance draw reading its transform
// through the instance buffer, like the GBuffer pass (R9.1).
struct PushConstants {
    float4x4      view_proj;
    InstanceData* instances;  // indexed by instance_index() (includes firstInstance)
    uint          decal_count; // R24.2: forward decals this frame (0: none bound)
    uint          pad;
    float4   camera_pos;      // xyz, w = IBL intensity
    float4   light_direction; // xyz = to light, w = the HDR pre-exposure (R22.2.1)
    float4   light_color;     // rgb, w intensity
    float4   ambient;         // rgb, w unused
    float4   csm_filter;      // PCF radius, tan(sun size), normal bias, depth bias
    float4   csm_misc;        // x sun shadow mode (0 none, 1 CSM, 2 + translucent tint),
                              // y filter noise offset per frame
}
[[vk::push_constant]] PushConstants pc;

ConstantBuffer<PbrMaterialParams> g_params;
Texture2D    g_base_color;
Texture2D    g_normal;
Texture2D    g_metallic_roughness;
Texture2D    g_emissive;
Texture2D    g_occlusion;
SamplerState g_samp;
Texture2D    g_scene_color;   // copied opaque HDR, blurred mip chain
SamplerState g_scene_sampler;
TextureCube  g_irradiance;    // split-sum IBL (glass reflections)
TextureCube  g_prefiltered;
Texture2D    g_brdf_lut;
SamplerState g_ibl_sampler;
Texture2D    g_thickness;     // KHR_materials_volume (G channel)
// The sun's cascaded shadow map (issue #487), as the lighting pass binds it;
// fallbacks are bound and never read while csm_misc.x is 0.
Texture2DArray                g_shadow_map;
Texture2DArray                g_shadow_transmittance;
SamplerComparisonState        g_shadow_cmp;
SamplerState                  g_shadow_point;
StructuredBuffer<CascadeData> g_cascades;
// Clustered lights (light_cull.slang output; dims.w = 0 when there are none).
ConstantBuffer<ClusterParams> g_cluster_params;
StructuredBuffer<GpuLight>    g_lights;
StructuredBuffer<uint2>       g_cluster_grid;    // offset, count
StructuredBuffer<uint>        g_cluster_indices;
ConstantBuffer<MediaFrame>    g_media;
Texture3D                     g_media_ap;
Texture3D                     g_media_fog;
Texture2D                     g_media_transmittance;
TextureCube                   g_media_irradiance; // the fog's ambient
// The radiance cache (R15.2; zeroed constants without one: covers nothing).
ConstantBuffer<ProbeVolumeConstants> g_gi_volume;
Texture2D                     g_gi_irradiance;
Texture2D                     g_gi_visibility;
Texture2D                     g_gi_probe_data;

// The sun reaching `world_pos` through the cascaded shadow map (rgb: tinted by
// translucent casters): the lighting pass's lookup (lib/csm.slang
// csm_sun_visibility) with the same cascade selection, PCF / PCSS filter and
// normal offset. `n` faces the sun's side of a pane when lit from it. The
// lighting pass's contact-shadow march needs the opaque depth and is not part
// of this lookup.
float3 sun_visibility(VsOut input, float3 n, float3 to_light) {
    if (pc.csm_misc.x < 0.5) {
        return float3(1.0, 1.0, 1.0);
    }
    float view_dist = mul(pc.view_proj, float4(input.world_pos, 1.0)).w;
    float noise = interleaved_gradient_noise(input.clip.xy + pc.csm_misc.y);
    uint cascade;
    return csm_sun_visibility(g_cascades[0], g_shadow_map, g_shadow_cmp, g_shadow_point,
                              g_shadow_transmittance, pc.csm_misc.x, pc.csm_filter,
                              input.world_pos, n, to_light, view_dist, noise, cascade);
}

// The cache's indirect light around `n` at `p` over `fallback`.
GiSample gi_at(float3 p, float3 n, float3 view_dir, float3 fallback) {
    ProbeVolumeCache cache;
    cache.c = g_gi_volume;
    cache.irradiance_atlas = g_gi_irradiance;
    cache.visibility_atlas = g_gi_visibility;
    cache.probe_data = g_gi_probe_data;
    cache.linear_clamp = g_ibl_sampler;
    cache.history_only = false; // drawn after this frame's blend
    return gi_surface(cache, p, n, view_dir, fallback);
}

// The media between the camera and this fragment (rgb in-scattering, a
// transmittance). The in-scattering is stored pre-exposed (907fe58e) while
// this pass shades in scene units: they agree while the pre-exposure is 1,
// and R22.2.1 (#127), which makes it live, pre-exposes this pass's output
// too (as it does the composite's surfaces).
float4 media_at(VsOut input) {
    // SV_Position is in pixels; MediaFrame.viewport holds 1 / the render
    // extent (pc.light_direction.w is the pre-exposure since R22.2.1).
    float2 uv = input.clip.xy * g_media.viewport.xy;
    return media_in_front(g_media, g_media_ap, g_media_fog, g_media_irradiance, g_media_transmittance,
                          g_ibl_sampler, uv, input.world_pos);
}

public struct VsIn {
    public float3 position : POSITION;
    public float3 normal   : NORMAL;
    public float2 uv       : TEXCOORD0;
    public float4 tangent  : TANGENT;
}

public struct VsOut {
    public float4 clip      : SV_Position;
    public float3 world_pos : POSITION0;
    public float3 world_n   : NORMAL;
    public float4 world_t   : TANGENT;
    public float2 uv        : TEXCOORD0;
    // Volume thickness scale of the node transform (KHR_materials_volume
    // thickness is in local units): length of M applied to a unit diagonal.
    public nointerpolation float thickness_scale : TEXCOORD1;
}

public VsOut transparent_vertex(VsIn input) {
    InstanceData inst = pc.instances[instance_index()];
    VsOut o;
    float4 world = inst.world_position(input.position);
    o.world_pos = world.xyz;
    o.clip = mul(pc.view_proj, world);
    // Cofactor normal matrix (non-uniform scale) + mirrored tangent handedness.
    o.world_n = normalize(inst.world_normal(input.normal));
    float4 t = inst.world_tangent(input.tangent);
    o.world_t = float4(normalize(t.xyz), t.w);
    o.uv = input.uv;
    o.thickness_scale =
        length(mul((float3x3)inst.model, float3(0.577350, 0.577350, 0.577350)));
    return o;
}

// Schlick Fresnel with a roughness cap, for the view-dependent environment terms.
float3 fresnel_schlick_roughness(float ndotv, float3 f0, float roughness) {
    float3 fmax = max(float3(1.0 - roughness, 1.0 - roughness, 1.0 - roughness), f0);
    return f0 + (fmax - f0) * pow(saturate(1.0 - ndotv), 5.0);
}

// The reflected diffuse lobe of glass's non-transmitting fraction `opaque`
// (1 - KHR_materials_transmission factor, lowered further where a decal
// covers it, R24.2): glTF mixes the dielectric diffuse BRDF with the
// specular BTDF by the transmission factor, so that fraction is lit by every
// light like an opaque surface (Fresnel-weighted as pbr_surface_brdf).
float3 glass_reflected_diffuse(float3 N, float3 V, float3 L, float3 albedo, float metallic,
                               float3 f0, float opaque) {
    float3 h = normalize(V + L);
    float ndotl = max(dot(N, L), 0.0);
    float3 F = pbr_f_schlick(max(dot(V, h), 0.0), f0);
    return (1.0 - F) * (1.0 - metallic) * albedo * (opaque * ndotl * 0.318309886);
}

// Sum of the clustered lights at `world_pos`: full BRDF (diffuse + specular)
// or, for glass (`specular_only`), the specular lobe plus the diffuse of its
// non-transmitting fraction. `transmission` is the diffuse transmission
// share (reflected diffuse scaled by (1 - t), lights behind the surface shine
// through it) — for glass, its specular transmission factor.
float3 clustered_lighting(float3 world_pos, float3 N, float3 V, float3 albedo, float metallic,
                          float roughness, float3 f0, bool specular_only, float transmission) {
    float3 sum = float3(0.0, 0.0, 0.0);
    if (g_cluster_params.dims.w == 0) {
        return sum;
    }
    uint2 range = g_cluster_grid[cluster_index_of_world(g_cluster_params, world_pos)];
    float ndotv = max(dot(N, V), 1e-4);
    float a = pbr_punctual_alpha(roughness); // finite highlight (issue #45)
    for (uint k = 0; k < range.y; ++k) {
        GpuLight light = g_lights[g_cluster_indices[range.x + k]];
        float3 L;
        float3 radiance;
        if (!light_incident(light, world_pos, L, radiance)) {
            continue;
        }
        if (specular_only) {
            float3 h = normalize(V + L);
            float ndotl = max(dot(N, L), 0.0);
            sum += (pbr_d_ggx(max(dot(N, h), 0.0), a) * pbr_v_smith(ndotv, ndotl, a) *
                        pbr_f_schlick(max(dot(V, h), 0.0), f0) * ndotl +
                    glass_reflected_diffuse(N, V, L, albedo, metallic, f0, 1.0 - transmission)) *
                   radiance;
        } else {
            sum += (pbr_surface_brdf(N, V, L, albedo, metallic, roughness, 1.0 - transmission) +
                    diffuse_transmission(N, V, L, albedo * (1.0 - metallic), transmission)) *
                   radiance;
        }
    }
    return sum;
}

public float4 transparent_fragment<D : IForwardDecals>(VsOut input, D decals) {
    // World-position derivatives for the decals' texture footprint, taken
    // here in uniform control flow (the decal loop is not).
    const float3 dpdx = ddx(input.world_pos);
    const float3 dpdy = ddy(input.world_pos);
    float4 base = g_params.base_color_factor;
    if ((g_params.flags & MATERIAL_HAS_BASE_COLOR) != 0) {
        base *= g_base_color.Sample(g_samp, material_transform_uv(g_params, MATERIAL_SLOT_BASE_COLOR, input.uv));
    }
    float3 albedo = base.rgb;
    float  alpha = base.a;
    // glTF MASK on a forward-drawn (transmissive) material: cut out below the
    // cutoff, fully covering above it.
    if ((g_params.flags & MATERIAL_ALPHA_MASK) != 0) {
        if (alpha < g_params.alpha_cutoff) {
            demote_fragment();
        }
        alpha = 1.0;
    }

    float metallic = g_params.metallic_factor;
    float roughness = g_params.roughness_factor;
    if ((g_params.flags & MATERIAL_HAS_METALLIC_ROUGHNESS) != 0) {
        float3 mr = g_metallic_roughness.Sample(g_samp, material_transform_uv(g_params, MATERIAL_SLOT_METALLIC_ROUGHNESS, input.uv)).rgb;
        roughness *= mr.g;
        metallic *= mr.b;
    }
    float3 nts = float3(0, 0, 1);
    if ((g_params.flags & MATERIAL_HAS_NORMAL) != 0) {
        // Reconstruct Z from XY (see material.slang): robust against degenerate
        // or mip-filtered texels that would otherwise flip the normal backwards.
        float2 nxy = g_normal.Sample(g_samp, material_transform_uv(g_params, MATERIAL_SLOT_NORMAL, input.uv)).xy * 2.0 - 1.0;
        nxy *= g_params.normal_scale;
        float nz = sqrt(saturate(1.0 - dot(nxy, nxy)));
        nts = normalize(float3(nxy, max(nz, 1e-3)));
    }
    float occ = 1.0;
    if ((g_params.flags & MATERIAL_HAS_OCCLUSION) != 0) {
        occ = lerp(1.0, g_occlusion.Sample(g_samp, material_transform_uv(g_params, MATERIAL_SLOT_OCCLUSION, input.uv)).r,
                   g_params.occlusion_strength);
    }
    float3 emissive = g_params.emissive_factor.rgb;
    if ((g_params.flags & MATERIAL_HAS_EMISSIVE) != 0) {
        emissive *= g_emissive.Sample(g_samp, material_transform_uv(g_params, MATERIAL_SLOT_EMISSIVE, input.uv)).rgb;
    }

    float3 n = normalize(input.world_n);
    float3 t = normalize(input.world_t.xyz - n * dot(n, input.world_t.xyz));
    float3 b = cross(n, t) * input.world_t.w;
    float3 world_n = normalize(t * nts.x + b * nts.y + n * nts.z);

    // R24.2: the decals binned into this fragment's light cluster paint the
    // surface as the geometry faces it (before the view flip and specular
    // AA), as the deferred decals paint the GBuffer. Glass keeps its own tint
    // for the light it still transmits.
    const bool glass = (g_params.flags & MATERIAL_TRANSMISSION) != 0;
    const float3 glass_tint = albedo;
    float transmission_factor = g_params.transmission_factor;
    // Materials flagged no_decals (R24.3) take none.
    if (pc.decal_count > 0 && (g_params.flags & MATERIAL_NO_DECALS) == 0) {
        ForwardDecalSurface s;
        s.albedo = albedo;
        s.alpha = alpha;
        s.roughness = roughness;
        s.metallic = metallic;
        s.normal = world_n;
        s.transmission = transmission_factor;
        s.emission = float3(0.0, 0.0, 0.0);
        // Blended draws are always drawn two-sided; glass when its material is.
        const bool two_sided = !glass || (g_params.flags & MATERIAL_DOUBLE_SIDED) != 0;
        decals.apply(s, cluster_index_of_world(g_cluster_params, input.world_pos),
                     input.world_pos, dpdx, dpdy, two_sided);
        albedo = s.albedo;
        alpha = s.alpha;
        roughness = s.roughness;
        metallic = s.metallic;
        world_n = s.normal;
        transmission_factor = s.transmission;
        // R24.3: decal emission is light the surface itself sends: it joins the
        // material's emission (glass: the `own` term the media take; never the
        // transmitted scene colour, so it is not counted twice).
        emissive += s.emission;
    }

    float3 V = normalize(pc.camera_pos.xyz - input.world_pos);
    // Two-sided shading: blended geometry (and doubleSided glass) is rendered
    // with culling off, so flip the shading normal to face the viewer.
    if (dot(world_n, V) < 0.0) world_n = -world_n;
    float3 L = normalize(pc.light_direction.xyz);

    // Specular AA: widen roughness by sub-pixel normal variance (same as the
    // GBuffer pass) so glass highlights and reflections don't sparkle.
    roughness = pbr_specular_aa(world_n, roughness);

    // The sun through the cascaded shadow map, as the opaque lighting takes
    // it (issue #487): an occluder between the sun and this surface blocks
    // (or, if translucent, tints) its direct light. Every sun term below
    // takes it; the clustered lights and the IBL are unaffected.
    const float3 sun_vis = sun_visibility(input, world_n, L);

    if (glass) {
        float ndotv = max(dot(world_n, V), 1e-4);
        // Dielectric reflectance from the real index of refraction.
        float f0s = (g_params.ior - 1.0) / (g_params.ior + 1.0);
        float3 f0 = lerp(float3(f0s * f0s), albedo, metallic);
        float3 F = fresnel_schlick_roughness(ndotv, f0, roughness);

        // Refract the view ray into the medium, walk the volume thickness
        // (scaled by the node transform) and project the exit point back to
        // screen space. thickness = 0 (thin surface) degenerates to the
        // current pixel — tint and blur with no spatial offset.
        float thickness_world = g_params.thickness * input.thickness_scale;
        if ((g_params.flags & MATERIAL_HAS_THICKNESS) != 0) {
            thickness_world *= g_thickness.Sample(g_samp, material_transform_uv(g_params, MATERIAL_SLOT_THICKNESS, input.uv)).g;
        }
        float3 refr = refract(-V, world_n, 1.0 / g_params.ior);
        float3 exit_pos = input.world_pos + refr * thickness_world;
        float4 exit_clip = mul(pc.view_proj, float4(exit_pos, 1.0));
        float2 exit_uv = saturate(exit_clip.xy / max(exit_clip.w, 1e-4) * 0.5 + 0.5);

        // Rough transmission: sample the pre-blurred scene mip chain. The LOD
        // ramp follows the glTF sample viewer (ior tightens the blur).
        uint sw = 0, sh = 0, levels = 0;
        g_scene_color.GetDimensions(0, sw, sh, levels);
        float lod = log2(float(max(sw, 1u))) * roughness * saturate(g_params.ior * 2.0 - 2.0);
        float3 transmitted = g_scene_color.SampleLevel(g_scene_sampler, exit_uv, lod).rgb;
        transmitted *= glass_tint; // spec: transmitted light is tinted by base colour

        // Beer-Lambert absorption through the medium (KHR_materials_volume).
        if (g_params.attenuation.w > 0.0 && thickness_world > 0.0) {
            float3 sigma = -log(clamp(g_params.attenuation.rgb, 1e-3, 1.0)) /
                           g_params.attenuation.w;
            transmitted *= exp(-sigma * thickness_world);
        }

        // The radiance cache's indirect light where it covers the glass
        // (else the IBL irradiance), and its normalisation of the
        // environment's reflection (R15.2).
        GiSample gi = gi_at(input.world_pos, world_n, -V,
                            decode_ibl(g_irradiance.SampleLevel(g_ibl_sampler, world_n, 0.0)) *
                                pc.camera_pos.w);

        // Environment reflection: split-sum IBL, same as the deferred pass.
        float3 R = reflect(-V, world_n);
        float3 prefiltered =
            decode_ibl(g_prefiltered.SampleLevel(g_ibl_sampler, R, roughness * PREFILTER_MAX_LOD));
        float2 brdf = g_brdf_lut.SampleLevel(g_ibl_sampler, float2(ndotv, roughness), 0.0).rg;
        float3 spec_ibl = prefiltered * (F * brdf.x + brdf.y) * pc.camera_pos.w * gi.specular;

        // Sun: the specular highlight, and the diffuse of the fraction that
        // does not transmit.
        float3 h = normalize(V + L);
        float ndotl = max(dot(world_n, L), 0.0);
        float a = pbr_punctual_alpha(roughness); // finite highlight (issue #45)
        float3 sun_spec = pbr_d_ggx(max(dot(world_n, h), 0.0), a) *
                          pbr_v_smith(ndotv, ndotl, a) *
                          pbr_f_schlick(max(dot(V, h), 0.0), f0) * ndotl *
                          pc.light_color.rgb * pc.light_color.w * sun_vis;
        float3 sun_diffuse = glass_reflected_diffuse(world_n, V, L, albedo, metallic, f0,
                                                     1.0 - transmission_factor) *
                             pc.light_color.rgb * pc.light_color.w * sun_vis;

        // The non-transmitted fraction shades as regular dielectric diffuse.
        float3 diffuse = gi.irradiance * albedo * occ;

        float3 point_light = clustered_lighting(input.world_pos, world_n, V, albedo, metallic,
                                               roughness, f0, true, transmission_factor);

        // Light is pre-exposed (R22.2.1); the transmitted scene colour
        // already is, and holds the media in front of it. The light the
        // glass itself sends (reflection, diffuse, emission) takes the media
        // now (R27.4), and the in-scattering covers what the transmitted
        // part does not already carry.
        const float pre = pc.light_direction.w;
        float3 through = (1.0 - F) * transmission_factor * transmitted;
        float3 own = ((1.0 - F) * diffuse * (1.0 - transmission_factor) +
                      spec_ibl + sun_spec + sun_diffuse + point_light + emissive) * pre;
        float4 m = media_at(input);
        float cover = 1.0 - saturate((1.0 - max(F.r, max(F.g, F.b))) * transmission_factor);
        float3 color = through + own * m.a + m.rgb * cover;
        return float4(hdr_store(color), 1.0); // background already composited
    }

    // Diffuse transmission (KHR_materials_diffuse_transmission), as in the
    // deferred pass: the reflected diffuse loses the transmitted share, and a
    // light behind the surface shines through it. The ambient is uniform, so
    // it needs no split.
    const float transmission = saturate(g_params.diffuse_transmission);
    float3 lit = (pbr_surface_brdf(world_n, V, L, albedo, metallic, roughness,
                                   1.0 - transmission) +
                  diffuse_transmission(world_n, V, L, albedo * (1.0 - metallic), transmission)) *
                 pc.light_color.rgb * pc.light_color.w * sun_vis;
    lit += clustered_lighting(input.world_pos, world_n, V, albedo, metallic, roughness,
                              float3(0.04, 0.04, 0.04), false, transmission);
    float3 ambient = gi_at(input.world_pos, world_n, -V, pc.ambient.rgb).irradiance * albedo * occ;
    float4 m = media_at(input); // pre-exposed, as the light
    return float4(hdr_store((lit + ambient + emissive) * pc.light_direction.w * m.a + m.rgb),
                  alpha);
}
