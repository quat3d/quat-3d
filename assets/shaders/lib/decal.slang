// decal.slang — deferred box-projected decals (ROADMAP R24.1): the record
// DecalPass uploads, the frame constants its two kernels share
// (decal_cull.slang, decal_apply.slang) and the projection, fades, normal
// re-orientation and texture footprint. The CPU reference is
// engine/renderer/decal.hpp (decal.cpp); the tests compare the two.
//
// Screen-space deferred decals after Kim, "Screen Space Decals in Warhammer
// 40,000: Space Marine" (SIGGRAPH 2012): the GBuffer position under a pixel
// is moved into the decal's unit box [-0.5, 0.5]³; inside it the decal's
// texture (u along +X, v along +Z) blends over the GBuffer, faded by the
// angle between the surface and the projector (the box's +Y axis).

import csm; // mul_cols

// Channel bits (engine::renderer::decal_channel_*).
public static const uint DECAL_ALBEDO = 1u;
public static const uint DECAL_NORMAL = 2u;
public static const uint DECAL_ROUGHNESS = 4u;
public static const uint DECAL_METALLIC = 8u;
public static const uint DECAL_EMISSIVE = 16u; // R24.3
public static const uint DECAL_MIRRORED = 0x80000000u;
public static const uint DECAL_NO_TEXTURE = 0xFFFFFFFFu;

// std430; engine::renderer::DecalGpu (176 bytes).
public struct DecalGpu {
    public float4 box_to_world[3]; // rows of the 3x4 affine
    public float4 world_to_box[3]; // rows of its inverse
    public float4 color;           // linear tint rgb, a opacity
    public float4 surface;         // x roughness, y metallic, z normal strength, w edge fade
    public float4 fade;            // x cos(angle start), y cos(angle end), z distance (0 none), w length
    public uint4  textures;        // x albedo, y normal, z orm slot; w channels | DECAL_MIRRORED
    public float4 emissive;        // rgb emitted radiance (HDR units, as the GBuffer emissive target), w unused
}

// std430; engine::renderer::DecalBoundsGpu (decal_cull.slang's output).
public struct DecalBoundsGpu {
    public float4 rect;  // min x, min y, max x, max y in pixels (empty: min > max)
    public float4 depth; // x min NDC z, y max NDC z, z distance fade, w unused
}

// std140; DecalFrameConstants in decal_pass.cpp.
public struct DecalFrame {
    public float4 view_proj[4];     // world -> clip (jittered, as the GBuffer was drawn), columns
    public float4 inv_view_proj[4]; // clip -> world, columns
    public float4 camera;           // xyz world camera position, w unused
    public float4 extent;           // xy render extent px, z decal count, w mask words
}

float3 rows_apply(float4 rows[3], float3 p) {
    float4 h = float4(p, 1.0);
    return float3(dot(rows[0], h), dot(rows[1], h), dot(rows[2], h));
}

float3 rows_linear(float4 rows[3], float3 v) {
    return float3(dot(rows[0].xyz, v), dot(rows[1].xyz, v), dot(rows[2].xyz, v));
}

// GLSL smoothstep, with equal edges a hard step at the edge (decal.cpp).
float decal_smoothstep(float e0, float e1, float x) {
    if (!(e1 > e0)) {
        return x >= e1 ? 1.0 : 0.0;
    }
    float t = saturate((x - e0) / (e1 - e0));
    return t * t * (3.0 - 2.0 * t);
}

public float3 decal_local(DecalGpu d, float3 p) { return rows_apply(d.world_to_box, p); }

public bool decal_inside(float3 q) { return all(abs(q) <= 0.5); }

public float2 decal_uv(float3 q) { return float2(q.x + 0.5, q.z + 0.5); }

public float3 decal_axis_u(DecalGpu d) {
    return normalize(float3(d.box_to_world[0].x, d.box_to_world[1].x, d.box_to_world[2].x));
}

public float3 decal_axis_n(DecalGpu d) {
    return normalize(float3(d.box_to_world[0].y, d.box_to_world[1].y, d.box_to_world[2].y));
}

public float decal_angle_fade(DecalGpu d, float3 n) {
    float facing = dot(n, decal_axis_n(d));
    if (facing <= 0.0) {
        return 0.0;
    }
    return decal_smoothstep(d.fade.y, d.fade.x, facing);
}

public float decal_edge_fade(DecalGpu d, float local_y) {
    float e = d.surface.w;
    if (e <= 0.0) {
        return 1.0;
    }
    return 1.0 - decal_smoothstep(1.0 - e, 1.0, abs(local_y) * 2.0);
}

public float decal_distance_fade(DecalGpu d, float3 camera) {
    float distance = d.fade.z;
    if (distance <= 0.0) {
        return 1.0;
    }
    float3 q = clamp(decal_local(d, camera), -0.5, 0.5);
    float dist = length(rows_apply(d.box_to_world, q) - camera);
    return 1.0 - decal_smoothstep(distance - d.fade.w, distance, dist);
}

// The tangent-space normal `ts` moved onto the surface of unit normal `n`
// (decal_reorient_normal in decal.cpp): the frame's tangent is the decal's u
// axis projected into the surface plane, so the decal's bumps ride on the
// surface's own normal (its normal map included) instead of replacing it.
public float3 decal_reorient_normal(DecalGpu d, float3 n, float3 ts) {
    float3 t = decal_axis_u(d);
    t -= n * dot(n, t);
    if (dot(t, t) < 1e-8) {
        t = abs(n.y) < 0.99 ? cross(float3(0.0, 1.0, 0.0), n) : cross(float3(1.0, 0.0, 0.0), n);
    }
    t = normalize(t);
    float3 b = cross(n, t);
    if ((d.textures.w & DECAL_MIRRORED) != 0u) {
        b = -b;
    }
    return normalize(t * ts.x + b * ts.y + n * ts.z);
}

// The uv offset of the ray through pixel centre `pixel_centre` + `offset`
// hitting the plane (p, n), limited to `max_footprint`.
float2 decal_ray_offset(DecalGpu d, float4 inv_view_proj[4], float2 pixel_centre,
                        float2 extent, float3 p, float3 n, float max_footprint) {
    float2 ndc = pixel_centre / extent * 2.0 - 1.0;
    float4 a = mul_cols(inv_view_proj, float4(ndc, 0.0, 1.0));
    float4 b = mul_cols(inv_view_proj, float4(ndc, 1.0, 1.0));
    float3 o = a.xyz / a.w;
    float3 dir = b.xyz / b.w - o;
    float denom = dot(dir, n);
    float2 duv = float2(max_footprint, 0.0);
    if (abs(denom) > 1e-12) {
        float3 hit = o + dir * (dot(p - o, n) / denom);
        float3 dq = rows_linear(d.world_to_box, hit - p);
        duv = dq.xz;
    }
    float len = length(duv);
    if (!(len <= max_footprint)) {
        duv *= max_footprint / (isfinite(len) ? len : 1.0);
    }
    return duv;
}

// The decal's uv derivatives along screen x and y at pixel `pixel` whose
// surface point is `p` with unit geometric normal `n`: the rays through the
// neighbouring pixel centres intersected with the surface's plane (Igehy,
// "Tracing Ray Differentials", SIGGRAPH 1999). Unlike quad derivatives of
// the box coordinates they never span a depth edge into another surface
// (Wronski, "Fixing screen-space deferred decals", 2015), and compute
// shaders have no implicit derivatives anyway.
public void decal_uv_gradients(DecalGpu d, float4 inv_view_proj[4], float2 pixel, float2 extent,
                               float3 p, float3 n, float max_footprint, out float2 ddx_uv,
                               out float2 ddy_uv) {
    float2 c = pixel + 0.5;
    ddx_uv = decal_ray_offset(d, inv_view_proj, c + float2(1.0, 0.0), extent, p, n, max_footprint);
    ddy_uv = decal_ray_offset(d, inv_view_proj, c + float2(0.0, 1.0), extent, p, n, max_footprint);
}
