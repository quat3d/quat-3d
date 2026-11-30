// cloud_upsample.slang — depth-aware reconstruction of the quarter-
// resolution clouds (ROADMAP R13.4; #157).
//
// Each cloud texel is marched along one ray up to the scene behind its 2x2
// full-resolution block (cloud_march.slang scene_limit_km): the open sky, or
// the farthest surface of the block. That limit is stored with the texel
// (g channel of the cloud depth image) as its depth class. A full-resolution
// pixel may only take texels of its own class: a sky pixel next to a
// silhouette must not average in the texels whose march stopped at the
// mountain (no cloud, transmittance 1), which outlined every silhouette
// against a cloud with a band of thinned cloud, and a surface pixel must not
// take the sky texels' cloud from behind it. This is the joint bilateral
// upsample (Kopf et al., "Joint Bilateral Upsampling", SIGGRAPH 2007) with a
// depth range term, falling back to the nearest texel of the pixel's class
// in the 3x3 around it where no tap of the bilinear footprint matches: the
// edge problem of compositing a low-resolution pass over full-resolution
// geometry (Cantlay, "High-Speed, Off-Screen Particles", GPU Gems 3 ch. 23,
// 2007), as the cloud talks reconstruct their quarter-resolution march
// (Schneider 2015; Hillaire 2016). The temporal pass rejects history of
// another class for the same reason (cloud_temporal.slang).

// The limit stored for an open-sky texel (km; within half precision).
public static const float CLOUD_SKY_LIMIT_KM = 6.0e4;
// Relative distance difference beyond which two surface limits are of
// different classes (the class weight falls linearly to 0 there).
public static const float CLOUD_CLASS_RANGE = 0.25;

public bool cloud_limit_is_sky(float limit_km) {
    return limit_km >= 0.5 * CLOUD_SKY_LIMIT_KM;
}

// How well a texel marched to `texel_km` stands for a pixel whose scene lies
// at `pixel_km` (both sky: 1; sky against surface: 0; two surfaces: falling
// with their relative difference). CPU twin: cloud_reference::class_weight.
public float cloud_class_weight(float texel_km, float pixel_km) {
    bool ts = cloud_limit_is_sky(texel_km);
    bool ps = cloud_limit_is_sky(pixel_km);
    if (ts || ps) return ts == ps ? 1.0 : 0.0;
    float rel = abs(texel_km - pixel_km) / max(pixel_km, 1e-3);
    return saturate(1.0 - rel / CLOUD_CLASS_RANGE);
}

// The weights of the four bilinear taps (order (0,0), (1,0), (0,1), (1,1))
// at fractional position `f` between them, each multiplied by its class
// match with `pixel_km` and renormalised to sum to 1; all zero when no tap
// matches (the caller falls back or rejects). Used by the composite's
// upsample and by the temporal pass's history lookup, so neither blends a
// texel of another class at a silhouette. CPU twin:
// cloud_reference::class_tap_weights.
public float4 cloud_class_tap_weights(float2 f, float4 tap_km, float pixel_km) {
    float4 w = float4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
    w *= float4(cloud_class_weight(tap_km.x, pixel_km), cloud_class_weight(tap_km.y, pixel_km),
                cloud_class_weight(tap_km.z, pixel_km), cloud_class_weight(tap_km.w, pixel_km));
    float sum = w.x + w.y + w.z + w.w;
    return sum > 1e-4 ? w / sum : float4(0.0, 0.0, 0.0, 0.0);
}
