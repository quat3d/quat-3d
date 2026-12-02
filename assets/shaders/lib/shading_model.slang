// shading_model.slang — the GBuffer's shading-model ID (ROADMAP R14.2).
//
// The material target's alpha (RGBA8) used to be a plain coverage flag: 1
// where geometry was drawn, 0 for the background, and every reader tests
// `a < 0.5` for the background. It now also says how the lighting pass shades
// the pixel, as 1 - id / 255, so the standard model stays exactly 1.0 and
// every model keeps a >= 0.5 (the background test is unchanged; the weather
// pass writes the alpha back as it read it).
//
//   SHADING_MODEL_STANDARD  metallic-roughness PBR, KHR diffuse transmission
//                           (emissive.a), clearcoat (the clearcoat target).
//   SHADING_MODEL_FOLIAGE   two-sided foliage: the standard front lobes plus
//                           thin-translucency back lighting
//                           (lib/diffuse_transmission.slang
//                           foliage_transmission) with its own parameters in
//                           the clearcoat target (foliage has no coat):
//                           r = forward-scatter anisotropy g / FOLIAGE_MAX_G,
//                           g = wrap. emissive.a keeps the transmission share.

public static const uint SHADING_MODEL_STANDARD = 0u;
public static const uint SHADING_MODEL_FOLIAGE = 1u;

// Largest forward-scatter anisotropy the GBuffer stores (the clearcoat
// target's r maps [0, 1] onto [0, FOLIAGE_MAX_G]).
public static const float FOLIAGE_MAX_G = 0.95;

// The material target's alpha for shading model `id`.
public float shading_model_encode(uint id) {
    return 1.0 - float(id) * (1.0 / 255.0);
}

// The shading model of a material-target alpha >= 0.5 (geometry).
public uint shading_model_decode(float a) {
    return uint(round((1.0 - a) * 255.0));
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
