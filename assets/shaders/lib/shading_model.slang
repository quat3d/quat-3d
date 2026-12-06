// shading_model.slang — the GBuffer's shading model (ROADMAP R14.2).
//
// The shading-model target (SV_Target3, R8G8B8A8_UNORM; it began as the
// clearcoat target and keeps that name in the passes) says how the lighting
// pass shades a pixel and holds the model's own parameters:
//
//   SHADING_MODEL_STANDARD  a = 0: metallic-roughness PBR, KHR diffuse
//                           transmission (emissive.a); rg = clearcoat
//                           strength and perceptual roughness; b unused.
//   SHADING_MODEL_FOLIAGE   a = 1: two-sided foliage, the standard front
//                           lobes plus thin-translucency back lighting
//                           (lib/diffuse_transmission.slang
//                           foliage_transmission); r = forward-scatter
//                           anisotropy g / FOLIAGE_MAX_G, g = wrap (foliage
//                           has no coat), b = sqrt(canopy extinction /
//                           FOLIAGE_MAX_CANOPY_EXTINCTION): 0 for thin
//                           leaves, whose sun from behind is shadowed like
//                           any surface's, > 0 for a crown shell lit through
//                           its own thickness (csm_transmittance in
//                           lib/csm.slang). emissive.a keeps the
//                           transmission share.
//
// The alpha is a byte of bit fields (R24.3), written a quarter code above the
// byte and read back through shading_code_decode (floor(a * 255 + 0.5)), so
// Vulkan's float -> UNORM rounding (either neighbouring code) cannot change it:
//   bits 0..1  the shading model (SHADING_MODEL_*)
//   bit 2      SHADING_NO_DECALS: decals skip the surface (characters,
//              foliage, materials flagged no_decals)
// Writers and readers of the byte are listed in engine/renderer/mesh_pass.hpp
// (GBufferTargets::clearcoat); encode and decode only through the helpers
// here. The other targets' alphas belong to the parallax relief (R28): the
// material alpha is coverage and relief self-shadow, the albedo alpha the
// relief depth (lib/relief_shadow.slang). Mirrors
// engine::renderer::gbuffer_shading_model_mask / gbuffer_shading_no_decals.

public static const uint SHADING_MODEL_STANDARD = 0u;
public static const uint SHADING_MODEL_FOLIAGE = 1u;
public static const uint SHADING_MODEL_MASK = 3u;
public static const uint SHADING_NO_DECALS = 4u;

// The alpha byte of a pixel of `model` that takes decals unless `no_decals`.
public float shading_alpha_encode(uint model, bool no_decals) {
    const uint code = (model & SHADING_MODEL_MASK) | (no_decals ? SHADING_NO_DECALS : 0u);
    return (float(code) + 0.25) / 255.0;
}

// The byte the target's alpha holds.
public uint shading_code_decode(float4 target) {
    return uint(floor(target.a * 255.0 + 0.5));
}

// Largest forward-scatter anisotropy the GBuffer stores (r maps [0, 1] onto
// [0, FOLIAGE_MAX_G]).
public static const float FOLIAGE_MAX_G = 0.95;

// Largest canopy extinction (1/m) the GBuffer stores; mirrors
// engine::renderer::k_max_canopy_extinction.
public static const float FOLIAGE_MAX_CANOPY_EXTINCTION = 10.0;

// The target for a standard pixel with clearcoat `coat` and coat roughness
// `coat_roughness`.
public float4 shading_standard(float coat, float coat_roughness, bool no_decals = false) {
    return float4(saturate(coat), saturate(coat_roughness), 0.0,
                  shading_alpha_encode(SHADING_MODEL_STANDARD, no_decals));
}

// The target for a foliage pixel: forward scatter `g`, back-face wrap `wrap`
// and canopy extinction `sigma` (1/m; 0 = thin leaves).
public float4 shading_foliage(float g, float wrap, float sigma, bool no_decals = false) {
    return float4(saturate(g / FOLIAGE_MAX_G), saturate(wrap),
                  sqrt(saturate(sigma / FOLIAGE_MAX_CANOPY_EXTINCTION)),
                  shading_alpha_encode(SHADING_MODEL_FOLIAGE, no_decals));
}

// The shading model the target holds (geometry only).
public uint shading_model_decode(float4 target) {
    return shading_code_decode(target) & SHADING_MODEL_MASK;
}

// Whether decals may paint the pixel (R24.3).
public bool shading_receives_decals(float4 target) {
    return (shading_code_decode(target) & SHADING_NO_DECALS) == 0u;
}

// A foliage pixel's back-lighting parameters.
public struct FoliageLobe {
    public float g;     // Henyey–Greenstein forward-scatter anisotropy in [0, FOLIAGE_MAX_G]
    public float wrap;  // back-face wrap in [0, 1]
    public float sigma; // canopy extinction (1/m), 0 for thin leaves
}

public FoliageLobe foliage_lobe_unpack(float4 target) {
    FoliageLobe l;
    l.g = saturate(target.r) * FOLIAGE_MAX_G;
    l.wrap = saturate(target.g);
    const float s = saturate(target.b);
    l.sigma = s * s * FOLIAGE_MAX_CANOPY_EXTINCTION;
    return l;
}
