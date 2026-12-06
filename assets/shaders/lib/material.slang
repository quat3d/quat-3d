// material.slang — material model interface + glTF metallic-roughness PBR
// (Phase 3, Slice 3.4; IMaterial reshaped for authored material shaders, A6).
//
// Per CLAUDE.md, material variation is expressed with a Slang `interface` and
// `struct`s implementing it — never #ifdef soup. The GBuffer pass is written
// against IMaterial (lib/gbuffer_common.slang): StandardMaterial is the
// built-in implementation, and every material shader under
// assets/shaders/materials/ is another one, linked into the pass at compile
// time (lib/material_pass_gbuffer.slang). PbrMaterial is the bound parameter
// block (constants + glTF textures); which optional textures it samples is
// data-driven via the `flags` bitfield, so one specialized shader covers every
// texture permutation.
//
// This file has no entry point: it is a module, imported by passes via
// `import material;` and validated at build time into a .slang-module.

// Material flag bits: the one shader-side copy of
// engine::asset::MaterialTextureFlags (every pass imports these; the
// material_flags_match test checks them against the C++ enum).
// Which optional textures are present:
public static const uint MATERIAL_HAS_BASE_COLOR         = 1u << 0;
public static const uint MATERIAL_HAS_NORMAL             = 1u << 1;
public static const uint MATERIAL_HAS_METALLIC_ROUGHNESS = 1u << 2;
public static const uint MATERIAL_HAS_EMISSIVE           = 1u << 3;
public static const uint MATERIAL_HAS_OCCLUSION          = 1u << 4;
public static const uint MATERIAL_HAS_THICKNESS          = 1u << 8; // KHR_materials_volume (G)

// Alpha / transmission mode bits.
public static const uint MATERIAL_BLEND        = 1u << 5; // glTF BLEND (forward pass)
public static const uint MATERIAL_TRANSMISSION = 1u << 6; // KHR_materials_transmission
public static const uint MATERIAL_DOUBLE_SIDED = 1u << 7; // glTF doubleSided
public static const uint MATERIAL_ALPHA_MASK   = 1u << 9; // glTF MASK (lib/alpha_test.slang)
public static const uint MATERIAL_SEASONAL     = 1u << 10; // seasonal foliage (lib/seasonal.slang)
public static const uint MATERIAL_HAS_HEIGHT   = 1u << 11; // parallax occlusion (lib/parallax.slang, R28)
public static const uint MATERIAL_FOLIAGE      = 1u << 12; // foliage shading model + wind (R14.2)
public static const uint MATERIAL_NO_DECALS    = 1u << 13; // decals skip it (R24.3, relief_shadow.slang)

// Texture slot indices for the per-slot KHR_texture_transform arrays. Mirrors
// engine::asset::MaterialTextureSlot.
public static const uint MATERIAL_SLOT_BASE_COLOR         = 0;
public static const uint MATERIAL_SLOT_NORMAL             = 1;
public static const uint MATERIAL_SLOT_METALLIC_ROUGHNESS = 2;
public static const uint MATERIAL_SLOT_EMISSIVE           = 3;
public static const uint MATERIAL_SLOT_OCCLUSION          = 4;
public static const uint MATERIAL_SLOT_THICKNESS          = 5;

// Scalar material parameters. Layout mirrors engine::asset::PbrMaterialParams
// (std140, 416 bytes) exactly — keep the two definitions in sync.
public struct PbrMaterialParams {
    public float4 base_color_factor;
    public float4 emissive_factor;     // xyz used; w is padding
    public float  metallic_factor;
    public float  roughness_factor;
    public float  occlusion_strength;
    public float  normal_scale;
    public float  alpha_cutoff;
    public uint   flags;
    public float  transmission_factor; // KHR_materials_transmission
    public float  ior;                 // KHR_materials_ior
    public float4 attenuation;         // rgb = attenuation colour, w = distance (0 = none)
    public float  thickness;           // KHR_materials_volume thicknessFactor
    // KHR_materials_clearcoat factors + padding. Scalar floats, NOT a float3:
    // std140 would align a float3 to offset 96, desynchronising every later
    // field from the C++ layout at offset 84.
    public float  clearcoat_factor;
    public float  clearcoat_roughness;
    public float  diffuse_transmission; // KHR_materials_diffuse_transmission factor
    // KHR_texture_transform per texture slot: uv' = M * uv + offset. uv_mat
    // packs the 2x2 matrix rows as (m00, m01, m10, m11); offsets are packed two
    // per float4 (slot 2k -> xy, slot 2k+1 -> zw). Identity when absent.
    public float4 uv_mat[6];
    public float4 uv_offset[3];
    // Free parameters for material shaders (Primitive::shader_params); the
    // built-in material ignores them.
    public float4 shader_params[2];
    // Seasonal foliage (MATERIAL_SEASONAL, lib/seasonal.slang): one key per
    // season at its middle, rgb = base-colour multiplier, a = foliage density.
    public float4 season_ramp[4];
    public float4 season; // x = per-instance phase spread (years)
    // Parallax occlusion (MATERIAL_HAS_HEIGHT, R28): x = height scale
    // (TEXCOORD_0 units), y = reference plane (height-map value on the
    // polygon). The height map uses the normal slot's texture transform.
    public float4 parallax;
    // Foliage (MATERIAL_FOLIAGE, R14.2; engine/asset/material_foliage.hpp):
    // x = forward-scatter anisotropy g, y = back-face wrap (the GBuffer's
    // foliage lobe, lib/shading_model.slang); z = leaf flutter amplitude
    // (object units at 10 m/s), w = detail wave rate (Hz).
    public float4 foliage;
    // The model's main / branch bending (x bend, y branch, z sway, w natural
    // frequency Hz): resolved per draw on the CPU (FoliageWindDraw), unread here.
    public float4 foliage_wind;
    // x = canopy extinction (1/m; 0 = thin leaves): written to the GBuffer
    // for the lighting pass's canopy transmission (lib/shading_model.slang).
    public float4 foliage_canopy;
}

// Whether the material draws relief (a height map and a scale > 0); the
// engine::asset::material_has_relief test.
public bool material_has_relief(PbrMaterialParams p) {
    return (p.flags & MATERIAL_HAS_HEIGHT) != 0 && p.parallax.x > 0.0;
}

// Applies the KHR_texture_transform of `slot` to `uv`.
public float2 material_transform_uv(PbrMaterialParams p, uint slot, float2 uv) {
    float4 m = p.uv_mat[slot];
    float4 packed = p.uv_offset[slot >> 1];
    float2 offset = ((slot & 1u) == 0u) ? packed.xy : packed.zw;
    return float2(m.x * uv.x + m.y * uv.y, m.z * uv.x + m.w * uv.y) + offset;
}

// Base colour (factor x texture, rgb linear, a = alpha) at `uv`: everything
// the alpha test and the translucent shadow casters need. Takes the resources
// directly so passes binding plain globals (shadow_material.slang) and the
// PbrMaterial parameter block share it.
public float4 material_base_color(PbrMaterialParams p, Texture2D tex, SamplerState samp,
                                  float2 uv) {
    float4 base = p.base_color_factor;
    if ((p.flags & MATERIAL_HAS_BASE_COLOR) != 0) {
        base *= tex.Sample(samp, material_transform_uv(p, MATERIAL_SLOT_BASE_COLOR, uv));
    }
    return base;
}

// Surface attributes produced at a shading point, consumed by the GBuffer pass.
public struct SurfaceSample {
    public float3 albedo;      // linear base colour
    public float3 normal_ts;   // tangent-space normal (unit length)
    public float  metallic;
    public float  roughness;
    public float  occlusion;
    public float3 emissive;
    public float  alpha;
    public float  clearcoat;           // KHR_materials_clearcoat strength
    public float  clearcoat_roughness; // perceptual coat roughness
    public float  transmission;        // KHR_materials_diffuse_transmission share (thin foliage)
}

// Everything a material sees at one shading point.
public struct MaterialInput {
    public float2 uv;        // TEXCOORD0 as authored (no texture transform)
    public float3 world_pos; // world-space position
    public float3 normal;    // interpolated world-space vertex normal (unit)
    public float3 view_dir;  // unit vector from the surface toward the camera
    public float  time;      // seconds on the renderer's material clock
    public PbrMaterialParams params; // the entity's material, incl. shader_params
    // The built-in glTF PBR result here (textures applied). Start from it and
    // change what the material is about; unused parts are compiled out.
    public SurfaceSample standard;
}

// A material: turns a shading point into surface attributes. Stateless — all
// inputs arrive in MaterialInput, so an implementation is a plain struct with
// one static function.
public interface IMaterial {
    static SurfaceSample evaluate(MaterialInput input);
}

// The built-in material: the glTF metallic-roughness result unchanged.
public struct StandardMaterial : IMaterial {
    public static SurfaceSample evaluate(MaterialInput input) { return input.standard; }
}

// How PbrMaterial reads its textures: implicit derivatives (the plain
// pass), or the gradients of the undisplaced pixel (relief, R28: a texture
// read at a parallax-displaced uv keeps the mip of the surface it shows
// instead of the march's discontinuous derivatives).
public interface ITextureLookup {
    float4 sample(Texture2D tex, SamplerState samp, PbrMaterialParams p, uint slot, float2 uv);
}

public struct ImplicitLookup : ITextureLookup {
    public float4 sample(Texture2D tex, SamplerState samp, PbrMaterialParams p, uint slot,
                         float2 uv) {
        return tex.Sample(samp, material_transform_uv(p, slot, uv));
    }
}

// SampleGrad with raw-uv derivatives, transformed per slot.
public struct GradientLookup : ITextureLookup {
    public float2 ddx_uv;
    public float2 ddy_uv;
    public float4 sample(Texture2D tex, SamplerState samp, PbrMaterialParams p, uint slot,
                         float2 uv) {
        const float4 m = p.uv_mat[slot];
        const float2 dx = float2(m.x * ddx_uv.x + m.y * ddx_uv.y, m.z * ddx_uv.x + m.w * ddx_uv.y);
        const float2 dy = float2(m.x * ddy_uv.x + m.y * ddy_uv.y, m.z * ddy_uv.x + m.w * ddy_uv.y);
        return tex.SampleGrad(samp, material_transform_uv(p, slot, uv), dx, dy);
    }
}

// glTF metallic-roughness PBR parameter block. Parameters live in a constant
// buffer; the five optional glTF textures share one sampler. Absent textures
// are skipped via `flags`, so unbound descriptors are never sampled.
public struct PbrMaterial {
    public ConstantBuffer<PbrMaterialParams> params;
    public Texture2D    base_color_tex;
    public Texture2D    normal_tex;
    public Texture2D    metallic_roughness_tex;
    public Texture2D    emissive_tex;
    public Texture2D    occlusion_tex;
    public SamplerState samp;
    // Parallax height map (MATERIAL_HAS_HEIGHT, R28; binding 7, after the
    // sampler, so the earlier bindings keep their slots).
    public Texture2D    height_tex;

    public SurfaceSample evaluate(float2 uv) {
        ImplicitLookup lookup;
        return evaluate_with(uv, lookup);
    }

    public SurfaceSample evaluate_with<L : ITextureLookup>(float2 uv, L lookup) {
        SurfaceSample s;

        float4 base = params.base_color_factor;
        if ((params.flags & MATERIAL_HAS_BASE_COLOR) != 0) {
            base *= lookup.sample(base_color_tex, samp, params, MATERIAL_SLOT_BASE_COLOR, uv);
        }
        s.albedo = base.rgb;
        s.alpha  = base.a;

        float metallic  = params.metallic_factor;
        float roughness = params.roughness_factor;
        if ((params.flags & MATERIAL_HAS_METALLIC_ROUGHNESS) != 0) {
            // glTF packs roughness in G, metallic in B.
            float3 mr = lookup.sample(metallic_roughness_tex, samp, params,
                                    MATERIAL_SLOT_METALLIC_ROUGHNESS, uv).rgb;
            roughness *= mr.g;
            metallic  *= mr.b;
        }
        s.metallic  = metallic;
        s.roughness = roughness;

        float3 n = float3(0, 0, 1);
        if ((params.flags & MATERIAL_HAS_NORMAL) != 0) {
            // Reconstruct Z from XY instead of trusting the blue channel: equal
            // for well-formed maps, but keeps mip-filtered or degenerate texels
            // (e.g. pure black) from producing backward-facing normals.
            float2 nxy = lookup.sample(normal_tex, samp, params, MATERIAL_SLOT_NORMAL, uv).xy * 2.0 - 1.0;
            nxy *= params.normal_scale;
            float nz = sqrt(saturate(1.0 - dot(nxy, nxy)));
            n = normalize(float3(nxy, max(nz, 1e-3)));
        }
        s.normal_ts = n;

        float occ = 1.0;
        if ((params.flags & MATERIAL_HAS_OCCLUSION) != 0) {
            occ = lerp(1.0,
                       lookup.sample(occlusion_tex, samp, params, MATERIAL_SLOT_OCCLUSION, uv).r,
                       params.occlusion_strength);
        }
        s.occlusion = occ;

        float3 emissive = params.emissive_factor.rgb;
        if ((params.flags & MATERIAL_HAS_EMISSIVE) != 0) {
            emissive *= lookup.sample(emissive_tex, samp, params, MATERIAL_SLOT_EMISSIVE, uv).rgb;
        }
        s.emissive = emissive;

        s.clearcoat = params.clearcoat_factor;
        s.clearcoat_roughness = params.clearcoat_roughness;
        s.transmission = params.diffuse_transmission;

        return s;
    }
}
