// relief_shadow.slang — how the GBuffer material target's alpha carries the
// parallax relief's self-shadow toward the sun (R28) without disturbing its
// coverage role (0 = background, >= 0.5 = geometry; lighting, SSR and the
// weather passes test `a < 0.5`).
//
// The target is R8G8B8A8_UNORM. A float that is not an exact code may be
// stored as either neighbouring code (Vulkan's float -> UNORM conversion:
// round-to-nearest is only recommended), so 0.5 itself (127.5) could land on
// 127 and read as background. The shadow is therefore quantised to the codes
// 128 (full shadow) .. 255 (lit) first and written a quarter code above its
// code: round-to-nearest, truncation and either-neighbour rounding all store
// that code or the one above, never one below 128. Surfaces without relief
// write 1.0 (code 255), which decodes to exactly 1.

// The alpha to write for `shadow` (0 = fully shadowed .. 1 = lit).
// floor(x + 0.5), not round(): SPIR-V Round leaves the rounding of ties to
// the driver, and the code must be the same on every GPU.
public float relief_shadow_encode(float shadow) {
    const float code = 128.0 + floor(127.0 * saturate(shadow) + 0.5);
    return saturate((code + 0.25) / 255.0);
}

// The shadow a stored alpha carries: exact on the stored codes (128 -> 0,
// 255 -> 1). The code is snapped to its integer first: `alpha * 255 - 128`
// can land an ULP off on some drivers (NVIDIA: contraction or the division's
// reciprocal), which made code 128 decode to 6e-8 instead of 0. Only
// meaningful on covered pixels (alpha >= 0.5).
public float relief_shadow_decode(float alpha) {
    const float code = floor(alpha * 255.0 + 0.5);
    return saturate((code - 128.0) / 127.0);
}

// ---- Relief depth in the GBuffer albedo's alpha (#459) ------------------------
//
// The soft self-shadow above and the relief's own cascade shadow (the relief
// shadow casters, shadow_material.slang) see the same occluders. Where the
// cascade resolves the relief, multiplying both squares the penumbra, so
// lighting fades the soft term out there. That needs the relief's depth
// beside the cascade's texel size, which only lighting knows (the cascades
// are fitted after the GBuffer, from its depth): the GBuffer writes the
// relief's world depth D into the albedo target's alpha, which nothing else
// reads (layout: engine/renderer/mesh_pass.hpp, gbuffer_albedo_format).
//
// Codes, as relief_shadow_encode's and for the same reasons (a quarter code
// above, so any float -> UNORM rounding keeps the code; covered pixels keep
// alpha >= 0.5, which tests and tools read as coverage):
//   255       no relief (every non-relief writer stores 1.0)
//   128..254  D on a log scale, 1 mm (128) .. 1 m (254), ~5.6 % per code
//   127       no relief, and decals skip the surface (R24.3: characters,
//             foliage, materials flagged no_decals); the highest code below
//             the relief range, so relief_depth_decode reads it as no relief
// Writers after the GBuffer (grass ground tint, weather, decals) modify rgb
// and write the alpha back unchanged. Mirrors
// engine::renderer::gbuffer_albedo_alpha_no_receiver (mesh_pass.hpp).

// The code that marks a surface decals must not paint.
public static const float ALBEDO_ALPHA_NO_RECEIVER_CODE = 127.0;

// The alpha to write for a surface decals skip (a quarter code above, as the
// relief codes, so float -> UNORM rounding keeps it).
public float albedo_alpha_no_receiver() {
    return (ALBEDO_ALPHA_NO_RECEIVER_CODE + 0.25) / 255.0;
}

// Whether the surface a stored albedo alpha describes takes decals.
public bool albedo_alpha_is_receiver(float alpha) {
    return floor(alpha * 255.0 + 0.5) != ALBEDO_ALPHA_NO_RECEIVER_CODE;
}

static const float RELIEF_DEPTH_MIN_M = 0.001;
static const float RELIEF_DEPTH_MAX_M = 1.0;
static const float RELIEF_DEPTH_CODES = 126.0; // codes 128 .. 254

// The alpha to write for a relief `depth_m` metres deep (<= 0: no relief).
public float relief_depth_encode(float depth_m) {
    if (!(depth_m > 0.0)) return 1.0;
    const float t = saturate(log2(depth_m / RELIEF_DEPTH_MIN_M) /
                             log2(RELIEF_DEPTH_MAX_M / RELIEF_DEPTH_MIN_M));
    const float code = 128.0 + floor(RELIEF_DEPTH_CODES * t + 0.5);
    return (code + 0.25) / 255.0;
}

// The relief depth (metres) a stored albedo alpha carries; 0 for code 255
// (no relief) and for codes below 128 (not a relief code).
public float relief_depth_decode(float alpha) {
    const float code = floor(alpha * 255.0 + 0.5);
    if (code < 128.0 || code >= 255.0) return 0.0;
    return RELIEF_DEPTH_MIN_M *
           exp2((code - 128.0) / RELIEF_DEPTH_CODES * log2(RELIEF_DEPTH_MAX_M / RELIEF_DEPTH_MIN_M));
}

// The cascade resolves the relief's shadow once the shadow's length spans
// RELIEF_RESOLVED_FROM filter footprints, and fully at RELIEF_RESOLVED_TO.
static const float RELIEF_RESOLVED_FROM = 1.0;
static const float RELIEF_RESOLVED_TO = 4.0;

// How much of the soft self-shadow to keep (1 all .. 0 none) for a relief
// `depth_m` deep lit at `cos_light` (n . l) where the cascade texel is
// `texel_world` metres and the PCF kernel `pcf_radius` texels.
//
// The relief casts its shadow at most L = D tan(theta) along the surface.
// The cascade's filter footprint is W = texel (1 + 2 pcf_radius): a shadow
// shorter than one footprint is smeared into it and lost, so the soft term
// stays whole (L <= W, weight exactly 1); spanning RELIEF_RESOLVED_TO
// footprints the cascade draws it, and the soft term goes (smoothstep
// between). L uses the full depth D, the longest shadow the relief can cast:
// conservative, it never fades a term the cascade cannot yet draw.
public float relief_shadow_weight(float depth_m, float cos_light, float texel_world,
                                  float pcf_radius) {
    if (!(depth_m > 0.0) || !(texel_world > 0.0)) return 1.0;
    const float c = clamp(cos_light, 0.05, 1.0);
    const float shadow_length = depth_m * sqrt(1.0 - c * c) / c;
    const float footprint = texel_world * (1.0 + 2.0 * max(pcf_radius, 0.0));
    return 1.0 - smoothstep(RELIEF_RESOLVED_FROM, RELIEF_RESOLVED_TO, shadow_length / footprint);
}

// The soft self-shadow `shadow` kept at `weight`. Exactly `shadow` at weight
// 1 (a lerp to 1 is not guaranteed to round-trip), so surfaces the cascade
// cannot resolve light exactly as before the fade existed.
public float relief_self_shadow(float shadow, float weight) {
    return weight >= 1.0 ? shadow : lerp(1.0, shadow, weight);
}
