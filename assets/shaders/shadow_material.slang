// shadow_material.slang — cascaded shadow casters that read their material
// (ROADMAP R12.11; issues #35 and #23).
//
// shadow.slang draws opaque casters depth-only with no fragment work. The
// casters here sample their material's base colour:
//   * fragment_masked — glTF MASK casters into the depth cascades: the same
//     alpha test as the GBuffer (lib/alpha_test.slang), so leaf cut-outs let
//     the sun through;
//   * fragment_seasonal — seasonal foliage casters (R25.2): the GBuffer's
//     leaf drop (lib/seasonal.slang), so fallen leaves cast no shadow;
//   * fragment_masked_dithered / fragment_seasonal_dithered — the same
//     casters fading out over the last metres of their caster distance
//     (R9.4.2): the dither discard composes with the alpha test and the leaf
//     drop, as the GBuffer's *_dithered entry points compose it;
//   * fragment_parallax / fragment_parallax_dithered — relief casters
//     (parallax occlusion, R28; opaque or MASK materials with a height map):
//     the march of the GBuffer's *_parallax entry points along the light
//     instead of the view, writing the displaced depth (conservative), so the
//     relief casts its shape and receivers compare at its apparent depth;
//   * fragment_translucent — transmissive (glass) and alpha-blended casters
//     into the translucency map instead of the depth cascades: each surface
//     the light crosses multiplies its transmittance into rgb, alpha keeps the
//     nearest such surface's depth (the pipeline blends rgb multiplicatively
//     and alpha with MIN). The lighting pass tints receivers behind that depth,
//     tap by tap inside the depth PCF / PCSS kernel (lib/csm.slang
//     sample_cascade).
// Per surface the light crosses, a blended caster of alpha a lets (1 - a)
// through, and a transmissive one transmission x (1 - F_avg) x base colour: a
// closed glass object has two such interfaces on every light path. F_avg is
// the cosine-weighted hemispherical average of the dielectric Fresnel term,
// not the Fresnel at the light's angle: the shadow map does not model
// refraction, so the light a curved surface reflects at grazing angles is not
// balanced by the light it bends toward the centre (the caustic). With the
// angle-dependent term the silhouette texels of a glass sphere went black and
// drew a dark rim around its shadow (issue #77). 1 - F_avg is exactly the
// fraction a sphere's interface transmits over its projected area, so the
// shadow still lets the right amount of light through overall. Beer-Lambert volume absorption belongs
// to the volume, not to an interface: KHR_materials_volume `thickness` is the
// whole medium under the surface, so it is applied once, on the face where
// the light enters (outward normal toward the sun), and a ray through a
// closed volume, which crosses one entering and one leaving face, is
// absorbed exactly once.

import alpha_test;
import csm;
import demote;
import foliage_wind;
import instancing;
import parallax;
import material;
import seasonal;

// Mirrors engine::renderer::ShadowMaterialPushConstants (96 bytes).
struct PushConstants {
    CascadeData*     cascades;
    InstanceData*    instances; // indexed through the visible list
    VisibleInstance* visible;   // this cascade's culled list, indexed by instance_index()
    uint             pad_a;
    uint             pad_b;
    float4           to_light;  // xyz = unit direction toward the sun
    uint          cascade;
    uint          alpha_hash; // 1: hashed alpha test (lib/alpha_test.slang), fixed seed
    float         season_phase; // year phase for seasonal casters (< 0: no season)
    uint          frame; // frame counter: the caster-distance fade dither (R9.4.2)
    // Foliage wind (R14.2, lib/foliage_wind.slang): the casters bend as the
    // GBuffer draws them. Per draw: wind_draw (FOLIAGE_WIND_NONE: still).
    InstanceWind*    wind;
    FoliageWindDraw* wind_draws;
    uint             wind_draw;
}
[[vk::push_constant]] PushConstants pc;

// The caster's world position: its instance transform, bent by the wind.
float4 caster_world(uint instance, InstanceData inst, float3 position) {
    if (pc.wind_draw == FOLIAGE_WIND_NONE) return inst.world_position(position);
    return float4(foliage_wind_position(pc.wind_draws[pc.wind_draw], inst.model, position,
                                        pc.wind[instance].current),
                  1.0);
}

ConstantBuffer<PbrMaterialParams> g_params;
Texture2D                         g_base_color;
SamplerState                      g_samp;
Texture2D                         g_height; // parallax height map (relief casters, R28)

struct VsIn {
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
}

struct VsOut {
    float4 clip    : SV_Position;
    float3 world_n : NORMAL;
    float2 uv      : TEXCOORD0;
    float  depth   : TEXCOORD1; // cascade depth (orthographic: w = 1)
    // Volume thickness scale of the node transform (KHR_materials_volume
    // thickness is in local units), as transparent.slang computes it.
    nointerpolation float thickness_scale : TEXCOORD2;
}

[shader("vertex")]
VsOut vertex_main(VsIn input) {
    const uint instance = pc.visible[instance_index()].index;
    InstanceData inst = pc.instances[instance];
    VsOut o;
    o.clip = csm_mul(pc.cascades[0], pc.cascade, caster_world(instance, inst, input.position));
    o.depth = o.clip.z / o.clip.w;
    o.world_n = inst.world_normal(input.normal);
    o.uv = input.uv;
    o.thickness_scale =
        length(mul((float3x3)inst.model, float3(0.577350, 0.577350, 0.577350)));
    return o;
}

// Alpha-tested casters only need the uv (pipeline vertex input: position at
// location 0, uv at location 1).
struct MaskedVsIn {
    float3 position : POSITION;
    float2 uv       : TEXCOORD0;
}

struct MaskedVsOut {
    float4 clip       : SV_Position;
    float2 uv         : TEXCOORD0;
    float3 object_pos : TEXCOORD1; // hashed alpha test domain, as in the GBuffer
}

[shader("vertex")]
MaskedVsOut vertex_masked(MaskedVsIn input) {
    const uint instance = pc.visible[instance_index()].index;
    InstanceData inst = pc.instances[instance];
    MaskedVsOut o;
    o.clip = csm_mul(pc.cascades[0], pc.cascade, caster_world(instance, inst, input.position));
    o.uv = input.uv;
    o.object_pos = input.position;
    return o;
}

// The caster-distance fade (R9.4.2): discards the texels the dither hides.
// `clip` is SV_Position in the fragment stage (the texel centre).
void caster_fade_test(float4 clip, float fade) {
    if (!lod_dither_keep(fade, lod_dither_noise(floor(clip.xy), pc.frame))) demote_fragment();
}

// Depth-only alpha-tested caster: nothing is written but depth. The same
// coverage as the GBuffer: hashed (fixed seed) when the GBuffer hashes.
void masked_caster_test(float2 uv, float3 object_pos) {
    float alpha = material_base_color(g_params, g_base_color, g_samp, uv).a;
    AlphaTestInput alpha_input;
    alpha_input.object_pos = object_pos;
    alpha_input.seed = pc.alpha_hash != 0 ? 0.0 : -1.0;
    AlphaMasked::test(alpha, g_params.alpha_cutoff, alpha_input);
}

[shader("fragment")]
void fragment_masked(MaskedVsOut input) {
    masked_caster_test(input.uv, input.object_pos);
}

// The same, fading out over the last metres of the caster distance (R9.4.2,
// shadow.slang fragment_dithered).
struct MaskedDitherVsOut {
    float4 clip       : SV_Position;
    float2 uv         : TEXCOORD0;
    nointerpolation float fade : TEXCOORD1;
    float3 object_pos : TEXCOORD2; // hashed alpha test domain
}

[shader("vertex")]
MaskedDitherVsOut vertex_masked_dithered(MaskedVsIn input) {
    VisibleInstance visible = pc.visible[instance_index()];
    InstanceData inst = pc.instances[visible.index];
    MaskedDitherVsOut o;
    o.clip = csm_mul(pc.cascades[0], pc.cascade, caster_world(visible.index, inst, input.position));
    o.uv = input.uv;
    o.fade = visible.fade;
    o.object_pos = input.position;
    return o;
}

[shader("fragment")]
void fragment_masked_dithered(MaskedDitherVsOut input) {
    masked_caster_test(input.uv, input.object_pos);
    caster_fade_test(input.clip, input.fade); // after the sampling: the dither last
}

// Seasonal foliage casters (R25.2, lib/seasonal.slang): the alpha test, then
// the same leaf drop as the GBuffer's fragment_seasonal, so fallen leaves
// cast no shadow. The *_dithered pair adds the caster-distance fade, as the
// GBuffer's fragment_seasonal_dithered adds the LOD crossfade: each discard
// is the same test in both passes.
struct SeasonalVsOut {
    float4 clip : SV_Position;
    float2 uv   : TEXCOORD0;
    float3 object_pos : TEXCOORD1;
    nointerpolation float instance_hash : TEXCOORD2;
}

SeasonalVsOut seasonal_vertex(MaskedVsIn input, uint instance) {
    const InstanceData inst = pc.instances[instance];
    SeasonalVsOut o;
    o.clip = csm_mul(pc.cascades[0], pc.cascade, caster_world(instance, inst, input.position));
    o.uv = input.uv;
    o.object_pos = input.position;
    o.instance_hash = seasonal_instance_hash(inst.world_position(float3(0.0, 0.0, 0.0)).xyz);
    return o;
}

// The material's alpha mode, then the leaf drop.
void seasonal_caster_test(SeasonalVsOut input) {
    float alpha = material_base_color(g_params, g_base_color, g_samp, input.uv).a;
    if ((g_params.flags & MATERIAL_ALPHA_MASK) != 0) {
        AlphaTestInput alpha_input;
        alpha_input.object_pos = input.object_pos;
        alpha_input.seed = pc.alpha_hash != 0 ? 0.0 : -1.0; // as fragment_masked
        AlphaMasked::test(alpha, g_params.alpha_cutoff, alpha_input);
    }
    SeasonInput s;
    s.phase = pc.season_phase;
    s.object_pos = input.object_pos;
    s.instance_hash = input.instance_hash;
    SeasonalFoliage::drop(g_params, s);
}

[shader("vertex")]
SeasonalVsOut vertex_seasonal(MaskedVsIn input) {
    return seasonal_vertex(input, pc.visible[instance_index()].index);
}

[shader("fragment")]
void fragment_seasonal(SeasonalVsOut input) {
    seasonal_caster_test(input);
}

struct SeasonalDitherVsOut {
    SeasonalVsOut seasonal;
    nointerpolation float fade : TEXCOORD3;
}

[shader("vertex")]
SeasonalDitherVsOut vertex_seasonal_dithered(MaskedVsIn input) {
    VisibleInstance visible = pc.visible[instance_index()];
    SeasonalDitherVsOut o;
    o.seasonal = seasonal_vertex(input, visible.index);
    o.fade = visible.fade;
    return o;
}

[shader("fragment")]
void fragment_seasonal_dithered(SeasonalDitherVsOut input) {
    seasonal_caster_test(input.seasonal);
    caster_fade_test(input.seasonal.clip, input.fade); // after the sampling: the dither last
}

// ---- Relief casters (parallax occlusion, R28) ------------------------------------

struct ReliefVsOut {
    float4 clip       : SV_Position;
    float3 world_pos  : POSITION0;
    float3 world_n    : NORMAL;
    float2 uv         : TEXCOORD0;
    float3 object_pos : TEXCOORD1; // hashed alpha test domain
    nointerpolation float fade : TEXCOORD2;
}

[shader("vertex")]
ReliefVsOut vertex_parallax(VsIn input) {
    VisibleInstance visible = pc.visible[instance_index()];
    InstanceData inst = pc.instances[visible.index];
    ReliefVsOut o;
    const float4 world = inst.world_position(input.position);
    o.clip = csm_mul(pc.cascades[0], pc.cascade, world);
    o.world_pos = world.xyz;
    o.world_n = inst.world_normal(input.normal);
    o.uv = input.uv;
    o.object_pos = input.position;
    o.fade = visible.fade;
    return o;
}

// The march along the light from the polygon point, the material's alpha
// test at the displaced uv (MASK materials, with the undisplaced gradients),
// and the displaced cascade depth. No LOD fade: the cascades keep the relief
// wherever the view might show it (a flat caster under a recessed receiver
// would shadow it), and the step count still follows the shadow texel.
float relief_caster_depth(ReliefVsOut input) {
    const float2 ddx_uv = ddx(input.uv);
    const float2 ddy_uv = ddy(input.uv);
    const float3 dpdx = ddx(input.world_pos);
    const float3 dpdy = ddy(input.world_pos);
    const float3 to_light = pc.to_light.xyz;
    float3 n = normalize(input.world_n);
    if (dot(n, to_light) < 0.0 && (g_params.flags & MATERIAL_DOUBLE_SIDED) != 0) n = -n;
    const ParallaxFrame frame = parallax_frame(dpdx, dpdy, ddx_uv, ddy_uv, n);
    ParallaxParams p;
    p.uv = input.uv;
    p.scale = g_params.parallax.x;
    p.reference = g_params.parallax.y;
    p.fade_with_lod = false;
    const float4 packed = g_params.uv_offset[MATERIAL_SLOT_NORMAL >> 1];
    const float2 offset = (MATERIAL_SLOT_NORMAL & 1u) == 0u ? packed.xy : packed.zw;
    const TextureHeightField field =
        texture_height_field(g_height, g_samp, g_params.uv_mat[MATERIAL_SLOT_NORMAL], offset,
                             ddx_uv, ddy_uv, p.texels_per_uv, p.lod);
    const ParallaxHit hit = parallax_march(field, frame, to_light, p);
    if ((g_params.flags & MATERIAL_ALPHA_MASK) != 0) {
        GradientLookup lookup;
        lookup.ddx_uv = ddx_uv;
        lookup.ddy_uv = ddy_uv;
        float alpha = g_params.base_color_factor.a;
        if ((g_params.flags & MATERIAL_HAS_BASE_COLOR) != 0) {
            alpha *= lookup.sample(g_base_color, g_samp, g_params, MATERIAL_SLOT_BASE_COLOR,
                                   hit.uv).a;
        }
        AlphaTestInput alpha_input;
        alpha_input.object_pos = input.object_pos;
        alpha_input.seed = pc.alpha_hash != 0 ? 0.0 : -1.0; // as fragment_masked
        AlphaMasked::test(alpha, g_params.alpha_cutoff, alpha_input);
    }
    // Orthographic cascade: the displaced point's depth, never nearer the
    // light than the polygon (SV_Position.z).
    const float4 c = csm_mul(pc.cascades[0], pc.cascade,
                             float4(input.world_pos - to_light * hit.travel, 1.0));
    return max(c.z / c.w, input.clip.z);
}

[shader("fragment")]
float fragment_parallax(ReliefVsOut input) : SV_DepthGreaterEqual {
    return relief_caster_depth(input);
}

[shader("fragment")]
float fragment_parallax_dithered(ReliefVsOut input) : SV_DepthGreaterEqual {
    const float depth = relief_caster_depth(input);
    caster_fade_test(input.clip, input.fade); // after the sampling: the dither last
    return depth;
}

// Cosine-weighted hemispherical average of the dielectric Fresnel
// reflectance for relative index `ior` (d'Eon & Irving 2011 fit; 0.09 at
// 1.5). Light crossing from the denser side reflects the same average.
float average_fresnel(float ior) {
    float eta = max(ior, 1.0 / max(ior, 1e-3));
    return (eta - 1.0) / (4.08567 + 1.00071 * eta);
}

// Light one translucent surface lets through (rgb), given its base colour and
// the volume thickness to absorb over (0 on faces where the light leaves the
// volume).
float3 surface_transmittance(float4 base, float thickness_world) {
    float opacity = (g_params.flags & MATERIAL_BLEND) != 0 ? base.a : 1.0;
    float3 through = float3(0.0, 0.0, 0.0);
    if ((g_params.flags & MATERIAL_TRANSMISSION) != 0) {
        float fresnel = average_fresnel(g_params.ior);
        float3 tint = base.rgb;
        if (g_params.attenuation.w > 0.0 && thickness_world > 0.0) {
            float3 sigma = -log(clamp(g_params.attenuation.rgb, 1e-3, 1.0)) /
                           g_params.attenuation.w;
            tint *= exp(-sigma * thickness_world);
        }
        // Metals do not transmit; the rest of the surface is the diffuse /
        // non-transmitted fraction, which blocks the sun like opaque matter.
        through = tint * (g_params.transmission_factor * (1.0 - g_params.metallic_factor) *
                          (1.0 - fresnel));
    }
    return (1.0 - opacity) + opacity * through;
}

[shader("fragment")]
float4 fragment_translucent(VsOut input) : SV_Target0 {
    float4 base = material_base_color(g_params, g_base_color, g_samp, input.uv);
    if ((g_params.flags & MATERIAL_ALPHA_MASK) != 0) {
        AlphaTestInput alpha_input;
        alpha_input.object_pos = float3(0.0, 0.0, 0.0);
        alpha_input.seed = -1.0; // transmittance map: the plain cutoff
        AlphaMasked::test(base.a, g_params.alpha_cutoff, alpha_input);
    }
    float3 n = normalize(input.world_n);
    // Absorb once per volume: on the light's entry face only.
    float thickness_world =
        dot(n, pc.to_light.xyz) > 0.0 ? g_params.thickness * input.thickness_scale : 0.0;
    return float4(surface_transmittance(base, thickness_world), saturate(input.depth));
}
