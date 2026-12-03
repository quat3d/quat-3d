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
