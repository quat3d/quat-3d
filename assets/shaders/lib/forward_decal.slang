// forward_decal.slang — decals on forward-shaded surfaces (ROADMAP R24.2).
//
// A forward pass builds a ForwardDecalSurface from its material and hands
// it, before lighting, to an IForwardDecals: NoForwardDecals (here) changes
// nothing; ClusteredForwardDecals (forward_decal_set.slang) applies the
// decals binned into the fragment's light cluster, in draw order. Each
// decal goes through forward_decal_opacity / forward_decal_apply, whose CPU
// reference is engine/renderer/decal_clusters.hpp (keep the two in step).

import decal;

// The surface before lighting (engine::renderer::ForwardDecalSurface).
public struct ForwardDecalSurface {
    public float3 albedo;
    public float  alpha;        // coverage (glTF BLEND alpha)
    public float  roughness;
    public float  metallic;
    public float3 normal;       // unit, world space, as the geometry faces
    public float  transmission; // KHR_materials_transmission factor
    public float3 emission;     // light the decals add (R24.3), HDR units
}

// What a decal's textures return at the fragment (ForwardDecalSamples).
public struct ForwardDecalSamples {
    public float4 albedo;    // white when the decal has none
    public float3 normal_ts; // +Z out of the surface; flat when none
    public float4 orm;       // 1 when none
}

public interface IForwardDecals {
    // Applies the decals covering `world_pos` (in light cluster `cluster`)
    // to `s`. `dpdx` / `dpdy` are the fragment's world-position derivatives,
    // taken in uniform control flow; `two_sided` surfaces take a decal on
    // the face toward its projector.
    public void apply(inout ForwardDecalSurface s, uint cluster, float3 world_pos, float3 dpdx,
                      float3 dpdy, bool two_sided);
}

public struct NoForwardDecals : IForwardDecals {
    public void apply(inout ForwardDecalSurface s, uint cluster, float3 world_pos, float3 dpdx,
                      float3 dpdy, bool two_sided) {}
}

bool flipped_toward(DecalGpu d, float3 n, bool two_sided) {
    return two_sided && dot(n, decal_axis_n(d)) < 0.0;
}

// The decal's opacity at `p` before its albedo texture's alpha (0 outside
// the box).
public float forward_decal_opacity(DecalGpu d, float distance_fade, float3 p, float3 normal,
                                   bool two_sided) {
    const float3 q = decal_local(d, p);
    if (!decal_inside(q)) {
        return 0.0;
    }
    const float3 n = flipped_toward(d, normal, two_sided) ? -normal : normal;
    return d.color.a * distance_fade * decal_angle_fade(d, n) * decal_edge_fade(d, q.y);
}

float2 limited(float2 g, float max_footprint) {
    const float len = length(g);
    if (!(len <= max_footprint)) {
        g *= max_footprint / (isfinite(len) ? len : 1.0);
    }
    return all(isfinite(g)) ? g : float2(max_footprint, 0.0);
}

// The decal's uv derivatives along screen x and y from the surface's own
// world-position derivatives (exact for the rasterised surface).
public void forward_decal_uv_gradients(DecalGpu d, float3 dpdx, float3 dpdy, float max_footprint,
                                       out float2 ddx_uv, out float2 ddy_uv) {
    const float3 ru = d.world_to_box[0].xyz;
    const float3 rv = d.world_to_box[2].xyz;
    ddx_uv = limited(float2(dot(ru, dpdx), dot(rv, dpdx)), max_footprint);
    ddy_uv = limited(float2(dot(ru, dpdy), dot(rv, dpdy)), max_footprint);
}

// One decal over `s` at `opacity` x its albedo texture's alpha: an opaque
// layer over the surface for the albedo channel (Porter-Duff "over": the
// coverage grows, a transmissive surface transmits only where uncovered),
// the deferred pass's blends for roughness, metallic and normal.
public void forward_decal_apply(inout ForwardDecalSurface s, DecalGpu d, float opacity,
                                ForwardDecalSamples samples, bool two_sided) {
    const float a = opacity * samples.albedo.a;
    if (!(a > 0.0)) {
        return;
    }
    const uint channels = d.textures.w;
    if ((channels & DECAL_ALBEDO) != 0u) {
        const float3 colour = d.color.rgb * samples.albedo.rgb;
        const float coverage = a + s.alpha * (1.0 - a);
        if (coverage > 0.0) {
            s.albedo = (colour * a + s.albedo * (s.alpha * (1.0 - a))) / coverage;
        }
        s.alpha = coverage;
        s.transmission *= 1.0 - a;
    }
    if ((channels & DECAL_EMISSIVE) != 0u) {
        s.emission += d.emissive.rgb * samples.albedo.rgb * a;
    }
    if ((channels & DECAL_ROUGHNESS) != 0u) {
        s.roughness = lerp(s.roughness, d.surface.x * samples.orm.g, a);
    }
    if ((channels & DECAL_METALLIC) != 0u) {
        s.metallic = lerp(s.metallic, d.surface.y * samples.orm.b, a);
    }
    if ((channels & DECAL_NORMAL) != 0u && d.textures.y != DECAL_NO_TEXTURE) {
        const bool flip = flipped_toward(d, s.normal, two_sided);
        const float3 n = flip ? -s.normal : s.normal;
        const float3 decal_n = decal_reorient_normal(d, n, samples.normal_ts);
        const float3 blended = lerp(n, decal_n, a);
        const float len2 = dot(blended, blended);
        const float3 out_n = len2 > 1e-12 ? blended * rsqrt(len2) : decal_n;
        s.normal = flip ? -out_n : out_n;
    }
}
