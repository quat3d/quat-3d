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

// ---- Foliage back lighting (SHADING_MODEL_FOLIAGE, ROADMAP R14.2) ----------
//
// The two-sided foliage shading model (lib/shading_model.slang) keeps the
// standard front lobes and replaces the lobe above with thin translucency
// shaped for leaves and grass, the structure of Unreal Engine's
// TwoSidedFoliage model:
//
//   * back-face irradiance with energy-conserving wrap (McAuley, "Energy-
//     Conserving Wrapped Diffuse", 2011): saturate((dot(-N, L) + w) /
//     (1 + w)^2). A leaf card's or a canopy shell's normal is a poor proxy
//     for the many leaves behind it, so light grazing the back still gets
//     through; w = 0 is the plain cosine above;
//   * a Henyey–Greenstein forward-scatter lobe (Henyey & Greenstein 1941)
//     around the light's direction of travel, independent of the normal:
//     leaves scatter strongly forward, so a backlit canopy glows against a
//     low sun. The lobe is normalised by its cosine-weighted integral over
//     the exit hemisphere for light straight behind the surface (closed form
//     below), so the transmitted exitance stays t times the back irradiance,
//     as in the uniform lobe it reduces to at g = 0;
//   * the transmitted colour is the albedo: measured leaf reflectance and
//     transmittance spectra are close in the visible (the PROSPECT model,
//     Jacquemoud & Baret 1990), and the GBuffer carries no separate colour.
//
// Sousa (GPU Gems 3, ch. 16) lights Crysis's leaves the same way: back-face
// diffuse through a translucency term, on the shadowed side's visibility.

// 4 x the cosine-weighted integral of the HG phase function over the
// forward hemisphere (light along -N): 1 at g = 0.
//   I(g) = (1 + g) / (2 g^2) [(1 - g + g^2) - (1 - g) sqrt(1 + g^2)]
// Below g = 0.05 the bracket cancels in fp32; (1 + g)^2 is its expansion to
// second order there (error < 1e-4).
public float foliage_hg_norm(float g) {
    if (g < 0.05) return (1.0 + g) * (1.0 + g);
    const float bracket = (1.0 - g + g * g) - (1.0 - g) * sqrt(1.0 + g * g);
    return 2.0 * (1.0 + g) * bracket / (g * g);
}

// The transmitted radiance factor for light from `L` seen from `V` through a
// foliage surface with normal `N` (facing the viewer), transmission share
// `t`, forward-scatter anisotropy `g` and wrap `wrap`: multiply by the
// light's radiance and visibility (looked up on the lit side).
public float3 foliage_transmission(float3 N, float3 V, float3 L, float3 albedo, float t, float g,
                                   float wrap) {
    if (t <= 0.0) return float3(0.0, 0.0, 0.0);
    const float w1 = 1.0 + wrap;
    const float back = saturate((dot(-N, L) + wrap) / (w1 * w1));
    if (back <= 0.0) return float3(0.0, 0.0, 0.0);
    const float mu = dot(V, -L); // 1: looking straight into the light through the leaf
    const float g2 = g * g;
    const float denom = max(1.0 + g2 - 2.0 * g * mu, 1.0e-6);
    const float phase = (1.0 - g2) / (denom * sqrt(denom)); // 4 pi x HG(g, mu)
    return t * albedo * (back * phase / (foliage_hg_norm(g) * DT_PI));
}
