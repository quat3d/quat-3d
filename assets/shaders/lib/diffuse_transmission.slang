// diffuse_transmission.slang — light through thin surfaces (leaves, grass
// blades, paper) in the deferred and forward lighting passes.
//
// Model (KHR_materials_diffuse_transmission): a fraction `t` of the diffuse
// lobe leaves through the back face instead of the front. Reflected diffuse
// is scaled by (1 - t) (the caller does that); the transmitted part is
// returned here: the irradiance on the back face, dot(-N, L), re-emitted
// toward the viewer, tinted by the surface's albedo (the GBuffer carries no
// separate transmission colour; for leaves the two are close).
//
// Thin foliage scatters strongly forward: seen against a low sun, a backlit
// blade glows. That view dependence follows Barré-Brisebois & Bouchard,
// "Approximating Translucency for a Fast, Cheap and Convincing
// Subsurface-Scattering Look" (GDC 2011): the light direction is distorted
// by the normal and the lobe is pow(saturate(dot(V, -(L + N * distortion))), p).
// Here that lobe only redistributes the transmitted light. It is normalised
// like a Phong lobe, by (p + 2) / 2: with the lobe on the normal its
// cosine-weighted integral over the hemisphere is pi, the same as the uniform
// (Lambert) exitance it is blended with, so the blend keeps the transmitted
// energy at t times the back-face irradiance (an off-axis lobe loses only what
// the hemisphere clips). Ghost of Tsushima's grass uses the same kind of
// backlit term (Wohllaib, GDC 2021).
//
// Shadowing: the caller multiplies by the light's visibility at the surface,
// as for reflection (a blade in a tree's shadow is not backlit), looked up on
// the lit (back) side when the light is behind (lighting.slang: n_shadow).
//
// Ambient: the transmitted share of the image-based diffuse is lit by the
// irradiance behind the surface, E(-N) (lighting.slang: ibl_ambient).
//
// Both the deferred lighting pass and the forward transparent pass
// (transparent.slang, blended materials) apply this split.

public static const float DT_PI = 3.14159265358979;
public static const float DT_DISTORTION = 0.3;    // normal bend of the light vector
public static const float DT_POWER = 4.0;         // forward-scatter lobe sharpness
public static const float DT_FORWARD_SHARE = 0.5; // forward lobe's share of the exitance

// The transmitted radiance factor for light from direction `L` (toward the
// light) seen from `V` (toward the viewer) through a surface with normal `N`:
// multiply by the light's radiance and visibility. Zero when t == 0 or when
// the light is on the front side.
public float3 diffuse_transmission(float3 N, float3 V, float3 L, float3 albedo, float t) {
    if (t <= 0.0) return float3(0.0, 0.0, 0.0);
    const float back = saturate(dot(-N, L)); // irradiance on the back face
    if (back <= 0.0) return float3(0.0, 0.0, 0.0);
    const float3 h = normalize(L + N * DT_DISTORTION);
    const float forward = pow(saturate(dot(V, -h)), DT_POWER) * (DT_POWER + 2.0) * 0.5;
    const float exitance = lerp(1.0, forward, DT_FORWARD_SHARE);
    return t * albedo * (back * exitance / DT_PI);
}
