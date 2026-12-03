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
//                           g = wrap. emissive.a keeps the transmission share,
//                           and the albedo target's alpha (unread for other
//                           models) the canopy extinction: 0 for thin leaves,
//                           whose sun from behind is shadowed like any
//                           surface's, > 0 for a crown shell lit through its
//                           own thickness (csm_transmittance in lib/csm.slang).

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

// Largest canopy extinction (1/m) the GBuffer stores; mirrors
// engine::renderer::k_max_canopy_extinction.
public static const float FOLIAGE_MAX_CANOPY_EXTINCTION = 10.0;

// The albedo target's alpha for a foliage pixel of canopy extinction `sigma`
// (1/m): 1 - sqrt(sigma / max), so thin leaves keep the alpha of 1 every
// other surface writes (tests read it as coverage), and the common crowns
// (0.25-1 /m) get the finer steps (0.02 /m at 0.5 /m).
public float foliage_canopy_pack(float sigma) {
    return 1.0 - sqrt(saturate(sigma / FOLIAGE_MAX_CANOPY_EXTINCTION));
}

public float foliage_canopy_unpack(float a) {
    const float s = 1.0 - saturate(a);
    return s * s * FOLIAGE_MAX_CANOPY_EXTINCTION;
}

public FoliageLobe foliage_lobe_unpack(float2 packed) {
    FoliageLobe l;
    l.g = saturate(packed.x) * FOLIAGE_MAX_G;
    l.wrap = saturate(packed.y);
    return l;
}
