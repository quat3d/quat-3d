// decal_cull.slang — the decal cull (ROADMAP R24.1), one thread per decal,
// before decal_apply.slang: a decal whose box lies outside the view frustum
// (every corner beyond one clip plane) or past its fade distance is culled;
// a visible one gets the pixel rectangle its corners project to (the whole
// screen when the box reaches behind the camera), its NDC depth range and
// its distance fade. The apply pass bins these into its screen tiles. The
// CPU reference is decal_screen_bounds (engine/renderer/decal.hpp).

import csm; // mul_cols
import decal;

ConstantBuffer<DecalFrame>         g_frame;
StructuredBuffer<DecalGpu>         g_decals;
RWStructuredBuffer<DecalBoundsGpu> g_bounds;

static const float MIN_W = 1e-5;

DecalBoundsGpu empty_bounds(float fade) {
    DecalBoundsGpu b;
    b.rect = float4(1.0, 1.0, 0.0, 0.0);
    b.depth = float4(0.0, 0.0, fade, 0.0);
    return b;
}

DecalBoundsGpu cull(DecalGpu d, float2 extent) {
    float fade = decal_distance_fade(d, g_frame.camera.xyz);
    if (fade <= 0.0) {
        return empty_bounds(0.0);
    }
    // Per clip plane (-x, +x, -y, +y, near, far): whether every corner lies beyond it.
    bool out_nx = true;
    bool out_px = true;
    bool out_ny = true;
    bool out_py = true;
    bool out_n = true;
    bool out_f = true;
    float2 lo = float2(1e30, 1e30);
    float2 hi = float2(-1e30, -1e30);
    float zlo = 1.0;
    float zhi = 0.0;
    bool behind = false;
    for (uint i = 0; i < 8; ++i) {
        float3 q = float3((i & 1u) != 0u ? 0.5 : -0.5, (i & 2u) != 0u ? 0.5 : -0.5,
                          (i & 4u) != 0u ? 0.5 : -0.5);
        float3 w = float3(dot(d.box_to_world[0], float4(q, 1.0)),
                          dot(d.box_to_world[1], float4(q, 1.0)),
                          dot(d.box_to_world[2], float4(q, 1.0)));
        float4 c = mul_cols(g_frame.view_proj, float4(w, 1.0));
        out_nx = out_nx && c.x < -c.w;
        out_px = out_px && c.x > c.w;
        out_ny = out_ny && c.y < -c.w;
        out_py = out_py && c.y > c.w;
        out_n = out_n && c.z < 0.0;
        out_f = out_f && c.z > c.w;
        if (c.w <= MIN_W) {
            behind = true;
            continue;
        }
        float3 ndc = c.xyz / c.w;
        lo = min(lo, ndc.xy);
        hi = max(hi, ndc.xy);
        zlo = min(zlo, ndc.z);
        zhi = max(zhi, ndc.z);
    }
    if (out_nx || out_px || out_ny || out_py || out_n || out_f) {
        return empty_bounds(0.0);
    }
    if (behind) {
        lo = float2(-1.0, -1.0);
        hi = float2(1.0, 1.0);
        zlo = 0.0;
        zhi = 1.0;
    }
    float2 pmin = floor((lo * 0.5 + 0.5) * extent);
    float2 pmax = floor((hi * 0.5 + 0.5) * extent);
    DecalBoundsGpu b;
    b.rect = float4(max(pmin, 0.0), min(pmax, extent - 1.0));
    b.depth = float4(saturate(zlo), saturate(zhi), fade, 0.0);
    if (b.rect.x > b.rect.z || b.rect.y > b.rect.w) {
        return empty_bounds(0.0);
    }
    return b;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint count = uint(g_frame.extent.z);
    if (tid.x >= count) {
        return;
    }
    g_bounds[tid.x] = cull(g_decals[tid.x], g_frame.extent.xy);
}
