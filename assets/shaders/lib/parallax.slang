// parallax.slang — parallax occlusion mapping (ROADMAP R28).
//
// Per-pixel relief from a height map: the view ray is marched through the
// height field in texture space with a linear search, and the crossing is
// refined with one secant step between the last two samples (N. Tatarchuk,
// "Practical Parallax Occlusion Mapping with Approximate Soft Shadows for
// Detailed Surface Rendering", GDC 2006 / ShaderX5). The hit's distance below
// the polygon along the ray is the pixel depth offset the GBuffer and shadow
// passes write (lib/gbuffer_common.slang, shadow_material.slang), and a short
// march from the hit toward the sun gives Tatarchuk's soft self-shadow.
//
// The texture-space frame comes from screen derivatives of the world
// position and TEXCOORD_0 (C. Schüler, "Normal Mapping without Precomputed
// Tangents", ShaderX5 2006): the in-plane world gradients of u and v map any
// world direction to its uv motion exactly, whatever the mesh's tangents,
// mirroring or UV shear. The height map is sampled with the derivatives taken
// before the march (SampleGrad), so the march adds no mip discontinuities.
//
// Conventions (engine/asset/material_parallax.hpp): height 1 = top; `scale`
// is the full relief depth in TEXCOORD_0 units; `reference` is the height-map
// value on the polygon (0 = top). Depths below are normalised: 0 at the top
// plane, 1 at the bottom.
//
// The CPU reference is engine/renderer/parallax.hpp (parallax.cpp): every
// constant and step here is mirrored there, and tests/render/
// parallax_gpu_test.cpp compares the two through parallax_probe.slang.

// Step counts of the view march: MAX at grazing angles, MIN head-on
// (Tatarchuk's angle-dependent count), and never more than the texels the
// ray crosses at the mip sampled.
public static const float PARALLAX_MIN_STEPS = 8.0;
public static const float PARALLAX_MAX_STEPS = 32.0;
// Self-shadow march toward the light.
public static const float PARALLAX_MIN_SHADOW_STEPS = 4.0;
public static const float PARALLAX_MAX_SHADOW_STEPS = 16.0;
// Occluder height (normalised depth) times this is full shadow.
public static const float PARALLAX_SHADOW_SHARPNESS = 16.0;
// The relief fades to flat between these mip levels of the height map (the
// detail is below a pixel there; normal mapping carries it).
public static const float PARALLAX_FADE_LOD_START = 3.0;
public static const float PARALLAX_FADE_LOD_END = 4.5;
// cos of the steepest angle the march extends to: below it the uv shift is
// that of this angle (bounds the march at silhouettes).
public static const float PARALLAX_MIN_COS = 0.05;

// A height field the march samples: H(uv) in [0, 1], 1 = top, at raw
// TEXCOORD_0. The material implementation reads a texture with fixed
// gradients; the probe an analytic field.
public interface IHeightField {
    float height(float2 uv);
}

// The surface's texture-space frame at a pixel.
public struct ParallaxFrame {
    public float3 grad_u;       // world gradient of u in the tangent plane (1 / m)
    public float3 grad_v;       // world gradient of v
    public float3 normal;       // unit normal on the viewed side
    public float  world_per_uv; // metres per uv unit (square root of the area ratio)
    public bool   valid;        // false: degenerate (edge-on, or uv constant)
}

// The frame from screen derivatives of the world position (dpdx, dpdy) and
// of TEXCOORD_0 (duvdx, duvdy), in the plane of `normal` (unit).
public ParallaxFrame parallax_frame(float3 dpdx, float3 dpdy, float2 duvdx, float2 duvdy,
                                    float3 normal) {
    ParallaxFrame f;
    f.normal = normal;
    // Schüler: with p1 = dpdx, p2 = dpdy, the vectors perpendicular to them
    // in the plane give the gradients of any linear function u through
    // grad u = (p2perp * du/dx + p1perp * du/dy) / dot(p1, p2perp).
    const float3 p2perp = cross(dpdy, normal);
    const float3 p1perp = cross(normal, dpdx);
    const float det = dot(dpdx, p2perp);
    f.grad_u = (p2perp * duvdx.x + p1perp * duvdy.x);
    f.grad_v = (p2perp * duvdx.y + p1perp * duvdy.y);
    // |grad u x grad v| is uv area per world area (times det^2 here).
    const float area = abs(dot(cross(f.grad_u, f.grad_v), normal));
    f.valid = abs(det) > 1e-20 && area > 1e-20 * det * det;
    const float inv = f.valid ? 1.0 / det : 0.0;
    f.grad_u *= inv;
    f.grad_v *= inv;
    f.world_per_uv = f.valid ? abs(det) / sqrt(area) : 0.0;
    return f;
}

// The uv shift across the full relief depth along unit direction `dir`
// leaving the surface (toward the viewer or the light): the ray going *into*
// the surface moves by -this * (depth fraction), shifted by `depth_m`
// metres of relief. `cos_out` receives the clamped cosine to the normal.
public float2 parallax_shift(ParallaxFrame f, float3 dir, float depth_m, out float cos_out) {
    cos_out = max(dot(dir, f.normal), PARALLAX_MIN_COS);
    return -float2(dot(f.grad_u, dir), dot(f.grad_v, dir)) * (depth_m / cos_out);
}

// What the march needs besides the field and the frame.
public struct ParallaxParams {
    public float2 uv;          // raw TEXCOORD_0 at the polygon
    public float  scale;       // relief depth, TEXCOORD_0 units
    public float  reference;   // height-map value on the polygon
    public float  texels_per_uv; // the height map's size (texels per uv, larger axis)
    public float  lod;         // the height map's mip at this pixel
    public bool   fade_with_lod; // the view march fades; the shadow casters keep full relief
}

public struct ParallaxHit {
    public float2 uv;     // displaced TEXCOORD_0
    public float  depth;  // normalised depth of the hit below the top plane
    public float  travel; // metres along the ray past the polygon (>= 0: the depth offset)
    public float  steps;  // linear-search steps taken (diagnostics, tests)
    public float  scale;  // the scale used after the LOD fade (0: no relief here)
}

// 1 at mip `lod` <= the fade start, 0 past its end.
public float parallax_lod_fade(float lod) {
    return 1.0 - saturate((lod - PARALLAX_FADE_LOD_START) /
                          (PARALLAX_FADE_LOD_END - PARALLAX_FADE_LOD_START));
}

// Linear-search step count for a ray shifting `shift` uv over the full
// depth, at cosine `cos_view`.
public float parallax_step_count(float2 shift, float cos_view, float texels_per_uv, float lod) {
    // floor(x + 0.5): SPIR-V's Round leaves halfway cases to the driver.
    const float by_angle =
        floor(lerp(PARALLAX_MAX_STEPS, PARALLAX_MIN_STEPS, saturate(cos_view)) + 0.5);
    const float texels = length(shift) * texels_per_uv / exp2(max(lod, 0.0));
    return min(by_angle, max(PARALLAX_MIN_STEPS, ceil(texels)));
}

// Marches the view ray: `to_eye` is the unit direction from the surface
// toward the viewer.
public ParallaxHit parallax_march<H : IHeightField>(H field, ParallaxFrame f, float3 to_eye,
                                                    ParallaxParams p) {
    ParallaxHit hit;
    hit.uv = p.uv;
    hit.depth = p.reference;
    hit.travel = 0.0;
    hit.steps = 0.0;
    hit.scale = p.fade_with_lod ? p.scale * parallax_lod_fade(p.lod) : p.scale;
    // Seen from behind (a single-sided surface's back face): no relief.
    if (!f.valid || hit.scale <= 0.0 || dot(to_eye, f.normal) <= 0.0) {
        hit.scale = 0.0;
        return hit;
    }
    const float depth_m = hit.scale * f.world_per_uv;
    float cos_view;
    const float2 shift = parallax_shift(f, to_eye, depth_m, cos_view);
    // The ray enters the relief at the top plane, `reference` above the polygon.
    const float2 top = p.uv - p.reference * shift;
    const float n = parallax_step_count(shift, cos_view, p.texels_per_uv, p.lod);
    const float dd = 1.0 / n;

    // Linear search: the first sample whose ray depth reaches the surface
    // (surface depth 1 - H). At the last step the ray depth is 1, which no
    // surface lies below, so it always ends.
    float prev_d = 0.0;
    float prev_f = -(1.0 - field.height(top)); // ray depth - surface depth
    float d = 0.0;
    float fd = prev_f;
    float i = 0.0;
    if (prev_f < 0.0) {
        for (i = 1.0; i <= n; i += 1.0) {
            d = i >= n ? 1.0 : i * dd; // exactly 1 at the last step
            fd = d - (1.0 - field.height(top + d * shift));
            if (fd >= 0.0) break;
            prev_d = d;
            prev_f = fd;
        }
        // Secant step between the samples bracketing the crossing.
        const float w = prev_f / (prev_f - fd);
        d = lerp(prev_d, d, w);
    } else {
        d = 0.0; // the top plane is the surface here
    }
    hit.steps = i;
    hit.depth = d;
    hit.uv = top + d * shift;
    hit.travel = max(d - p.reference, 0.0) * depth_m / cos_view;
    return hit;
}

// Tatarchuk's soft self-shadow from `hit` toward the unit direction
// `to_light`: 1 lit, 0 fully shadowed. Samples the relief between the hit and
// the top plane along the light ray; occluders near the hit weigh more.
public float parallax_self_shadow<H : IHeightField>(H field, ParallaxFrame f, ParallaxHit hit,
                                                    float3 to_light, ParallaxParams p) {
    if (hit.scale <= 0.0 || hit.depth <= 0.0 || dot(to_light, f.normal) <= 0.0) return 1.0;
    const float depth_m = hit.scale * f.world_per_uv;
    float cos_light;
    // Toward the light the ray rises: uv moves by -shift per unit of depth climbed.
    const float2 shift = parallax_shift(f, to_light, depth_m, cos_light);
    const float texels = length(shift) * hit.depth * p.texels_per_uv / exp2(max(p.lod, 0.0));
    const float m = clamp(ceil(texels), PARALLAX_MIN_SHADOW_STEPS, PARALLAX_MAX_SHADOW_STEPS);
    float occlusion = 0.0;
    // k = m reaches the top plane, where the weight (1 - t) is 0: skip it.
    for (float k = 1.0; k < m; k += 1.0) {
        const float t = k / m;                // share of the climb to the top plane
        const float d = hit.depth * (1.0 - t); // ray depth there
        const float s = 1.0 - field.height(hit.uv - (hit.depth - d) * shift);
        occlusion = max(occlusion, (d - s) * (1.0 - t));
    }
    return 1.0 - saturate(occlusion * PARALLAX_SHADOW_SHARPNESS);
}

// ---- The material's height map ----------------------------------------------

// A height texture sampled at a slot's KHR_texture_transform with the
// gradients of the undisplaced pixel.
public struct TextureHeightField : IHeightField {
    public Texture2D    tex;
    public SamplerState samp;
    public float4       uv_mat;    // rows (m00, m01, m10, m11)
    public float2       uv_offset;
    public float2       ddx_uv;    // transformed derivatives
    public float2       ddy_uv;

    public float2 transform(float2 uv) {
        return float2(uv_mat.x * uv.x + uv_mat.y * uv.y, uv_mat.z * uv.x + uv_mat.w * uv.y) +
               uv_offset;
    }
    public float height(float2 uv) {
        return tex.SampleGrad(samp, transform(uv), ddx_uv, ddy_uv).r;
    }
}

// The field for `tex` at transform (`uv_mat`, `uv_offset`) and raw derivatives
// `duvdx` / `duvdy`; `texels_per_uv` and `lod` receive its size (larger
// axis, transform scale included) and the mip at this pixel.
public TextureHeightField texture_height_field(Texture2D tex, SamplerState samp, float4 uv_mat,
                                               float2 uv_offset, float2 duvdx, float2 duvdy,
                                               out float texels_per_uv, out float lod) {
    TextureHeightField h;
    h.tex = tex;
    h.samp = samp;
    h.uv_mat = uv_mat;
    h.uv_offset = uv_offset;
    h.ddx_uv = float2(uv_mat.x * duvdx.x + uv_mat.y * duvdx.y, uv_mat.z * duvdx.x + uv_mat.w * duvdx.y);
    h.ddy_uv = float2(uv_mat.x * duvdy.x + uv_mat.y * duvdy.y, uv_mat.z * duvdy.x + uv_mat.w * duvdy.y);
    uint w = 1;
    uint hh = 1;
    tex.GetDimensions(w, hh);
    const float2 size = float2(float(w), float(hh));
    // The transform's largest stretch, so texel counts stay in raw uv.
    const float stretch = max(length(uv_mat.xz), length(uv_mat.yw));
    texels_per_uv = max(size.x, size.y) * stretch;
    const float footprint = max(length(h.ddx_uv * size), length(h.ddy_uv * size));
    lod = log2(max(footprint, 1e-8));
    return h;
}
