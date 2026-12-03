// shading_model.slang — the GBuffer's shading model (ROADMAP R14.2).
//
// How the lighting pass shades a pixel travels in the albedo target's alpha
// (RGBA8; no reader used it before, and the material target's alpha is the
// coverage mask plus the parallax self-shadow, lib/relief_shadow.slang):
//
//   code 255 (1.0)     SHADING_MODEL_STANDARD: metallic-roughness PBR, KHR
//                      diffuse transmission (emissive.a), clearcoat (the
//                      clearcoat target). Every surface writes it.
//   codes 128..254     SHADING_MODEL_FOLIAGE: two-sided foliage, the
//                      standard front lobes plus thin-translucency back
//                      lighting (lib/diffuse_transmission.slang
//                      foliage_transmission) with its parameters in the
//                      clearcoat target (foliage has no coat): r = forward-
//                      scatter anisotropy g / FOLIAGE_MAX_G, g = wrap.
//                      emissive.a keeps the transmission share, and the code
//                      the canopy extinction: FOLIAGE_CODE_THIN (253) for
//                      thin leaves, whose sun from behind is shadowed like
//                      any surface's, down to 128 for crown shells lit
//                      through their thickness (csm_transmittance in
//                      lib/csm.slang), square-root spaced.
//
// The alpha stays >= 0.5 on geometry. As in lib/relief_shadow.slang, a code
// is written a quarter code above itself: Vulkan's float -> UNORM conversion
// may store either neighbouring code, so the stored code is the code or the
// one above, and a foliage code (<= 253) never reaches 255.

public static const uint SHADING_MODEL_STANDARD = 0u;
public static const uint SHADING_MODEL_FOLIAGE = 1u;

// Largest forward-scatter anisotropy the GBuffer stores (the clearcoat
// target's r maps [0, 1] onto [0, FOLIAGE_MAX_G]).
public static const float FOLIAGE_MAX_G = 0.95;

// Largest canopy extinction (1/m) the GBuffer stores; mirrors
// engine::renderer::k_max_canopy_extinction.
public static const float FOLIAGE_MAX_CANOPY_EXTINCTION = 10.0;
static const float FOLIAGE_CODE_THIN = 253.0; // sigma = 0
static const float FOLIAGE_CODE_STEPS = 125.0; // code 128: the largest sigma

// The 8-bit code of an albedo-target alpha (snapped: `a * 255` can land an
// ULP off).
float albedo_alpha_code(float a) {
    return floor(saturate(a) * 255.0 + 0.5);
}

// The albedo target's alpha of a foliage pixel with canopy extinction
// `sigma` (1/m; 0 = thin leaves).
public float foliage_albedo_alpha(float sigma) {
    const float s = sqrt(saturate(sigma / FOLIAGE_MAX_CANOPY_EXTINCTION));
    const float code = FOLIAGE_CODE_THIN - floor(FOLIAGE_CODE_STEPS * s + 0.5);
    return (code + 0.25) / 255.0;
}

// The shading model an albedo-target alpha carries (geometry only).
public uint shading_model_decode(float albedo_a) {
    return albedo_alpha_code(albedo_a) >= 255.0 ? SHADING_MODEL_STANDARD : SHADING_MODEL_FOLIAGE;
}

// The canopy extinction (1/m) a foliage pixel's albedo alpha carries.
public float foliage_canopy_unpack(float albedo_a) {
    const float code = min(albedo_alpha_code(albedo_a), FOLIAGE_CODE_THIN);
    const float s = saturate((FOLIAGE_CODE_THIN - code) / FOLIAGE_CODE_STEPS);
    return s * s * FOLIAGE_MAX_CANOPY_EXTINCTION;
}

// A foliage pixel's back-lighting parameters, as the clearcoat target holds
// them.
public struct FoliageLobe {
    public float g;    // Henyey–Greenstein forward-scatter anisotropy in [0, FOLIAGE_MAX_G]
    public float wrap; // back-face wrap in [0, 1]
}

public float2 foliage_lobe_pack(float g, float wrap) {
    return float2(saturate(g / FOLIAGE_MAX_G), saturate(wrap));
}

public FoliageLobe foliage_lobe_unpack(float2 packed) {
    FoliageLobe l;
    l.g = saturate(packed.x) * FOLIAGE_MAX_G;
    l.wrap = saturate(packed.y);
    return l;
}
