// cloud_temporal.slang — temporal accumulation of the quarter-resolution
// clouds (ROADMAP R13.4, VolumetricCloudPass).
//
// Reprojection as in Schneider 2015 and Hillaire 2016: each texel's cloud
// point (its ray at the march's transmittance-weighted depth) is moved back
// by the wind drift of the last frame and projected with last frame's
// view-projection; the history found there is clamped to the current 3x3
// neighbourhood's colour box (Karis, "High Quality Temporal Supersampling",
// SIGGRAPH 2014 Advances — variance clipping, Salvi 2016) and blended with
// the current jittered march. Static views converge to the mean of many
// jitter offsets; disocclusions and off-screen history fall back to the
// current frame. The cloud depth is accumulated alongside (composite and
// next frame's reprojection use it). The history is read with four bilinear
// taps weighted by their depth class's match with this texel's and
// renormalised (lib/cloud_upsample.slang cloud_class_tap_weights): a texel
// of another class (marched to the sky last frame and to a surface now, or
// the reverse: a silhouette moved across it, or lies between the taps)
// contributes nothing, and history with no matching tap is rejected, so a
// silhouette's edge is never blended with the cloud behind it (#157). The
// class itself is this frame's.

import cloud_upsample;

static const float CLOUD_NO_DEPTH = 1.0e4;

// std140; engine::renderer::CloudTemporalGpu.
struct CloudTemporal {
    float4 inv_view_proj[4];  // this frame, clip -> world (render jitter removed)
    float4 prev_view_proj[4]; // last frame, world -> clip (render jitter removed)
    float4 camera;            // xyz world position (m), w history valid (0/1)
    float4 drift;             // xy cloud drift since last frame (m, world xz), z blend,
                              // w this frame's output scale / last frame's
    float4 extent;            // xy cloud extent
}
ConstantBuffer<CloudTemporal> g_temporal;

Texture2D    g_current;       // rgba16f (march output)
Texture2D    g_current_depth; // rg16f: cloud depth (km), depth class (km)
Texture2D    g_history;       // rgba16f (last frame's output)
Texture2D    g_history_depth; // rg16f, as g_current_depth
[format("rgba16f")] RWTexture2D<float4> g_out;
[format("rg16f")] RWTexture2D<float2>   g_out_depth;

float4 mul_cols4(float4 cols[4], float4 v) {
    return cols[0] * v.x + cols[1] * v.y + cols[2] * v.z + cols[3] * v.w;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    int2 size = int2(g_temporal.extent.xy);
    if (int(tid.x) >= size.x || int(tid.y) >= size.y) return;
    int2 coord = int2(tid.xy);
    float4 cur = g_current.Load(int3(coord, 0));
    float2 cur_dc = g_current_depth.Load(int3(coord, 0)).rg;
    float cur_depth = cur_dc.r;
    float cur_class = cur_dc.g;

    // Neighbourhood statistics (mean and standard deviation) of the current
    // march, for variance clipping of the history.
    float4 m1 = float4(0.0, 0.0, 0.0, 0.0);
    float4 m2 = float4(0.0, 0.0, 0.0, 0.0);
    float near_depth = cur_depth;
    float far_depth = cur_depth;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            int2 c = clamp(coord + int2(x, y), int2(0, 0), size - 1);
            float4 v = g_current.Load(int3(c, 0));
            m1 += v;
            m2 += v * v;
            float dn = g_current_depth.Load(int3(c, 0)).r;
            near_depth = min(near_depth, dn);
            far_depth = max(far_depth, dn);
        }
    }
    m1 /= 9.0;
    float4 sigma = sqrt(max(m2 / 9.0 - m1 * m1, 0.0));
    float4 box_min = m1 - 1.25 * sigma;
    float4 box_max = m1 + 1.25 * sigma;

    float4 result = cur;
    float result_depth = cur_depth;
    if (g_temporal.camera.w > 0.5) {
        // The cloud point this texel sees (the nearest neighbourhood depth:
        // reproject edges with the cloud in front), moved back by the drift.
        float2 uv = (float2(coord) + 0.5) / float2(size);
        float4 far_h = mul_cols4(g_temporal.inv_view_proj, float4(uv * 2.0 - 1.0, 1.0, 1.0));
        float4 near_h = mul_cols4(g_temporal.inv_view_proj, float4(uv * 2.0 - 1.0, 0.5, 1.0));
        float3 dir = normalize(far_h.xyz / far_h.w - near_h.xyz / near_h.w);
        float dist_m = min(near_depth, CLOUD_NO_DEPTH) * 1000.0;
        float3 world = g_temporal.camera.xyz + dir * dist_m;
        world.xz -= g_temporal.drift.xy;
        float4 clip = mul_cols4(g_temporal.prev_view_proj, float4(world, 1.0));
        if (clip.w > 0.0) {
            float2 prev_uv = clip.xy / clip.w * 0.5 + 0.5;
            // The history's four bilinear taps, each weighted by its class
            // match with this texel and renormalised: a lookup between a
            // texel of this class and one of another (a silhouette half a
            // texel away) takes the matching one alone; none matching
            // rejects the history.
            float2 p = prev_uv * float2(size) - 0.5;
            int2 i0 = int2(floor(p));
            int2 t[4];
            float4 tap_class;
            for (int k = 0; k < 4; ++k) {
                t[k] = clamp(i0 + int2(k & 1, k >> 1), int2(0, 0), size - 1);
                tap_class[k] = g_history_depth.Load(int3(t[k], 0)).g;
            }
            float4 w = cloud_class_tap_weights(p - float2(i0), tap_class, cur_class);
            if (all(prev_uv >= 0.0) && all(prev_uv <= 1.0) && any(w > 0.0)) {
                float4 hist = float4(0.0, 0.0, 0.0, 0.0);
                float hist_depth = 0.0;
                for (int k = 0; k < 4; ++k) {
                    hist += w[k] * g_history.Load(int3(t[k], 0));
                    hist_depth += w[k] * g_history_depth.Load(int3(t[k], 0)).r;
                }
                hist.rgb *= g_temporal.drift.w; // last frame's units -> this frame's
                // The depth history is clipped to the neighbourhood's range like
                // the colour: a texel that gains a cloud must not keep the
                // "no cloud" depth (1e4 km) for ~1/alpha frames.
                hist_depth = clamp(hist_depth, near_depth, far_depth);
                hist = clamp(hist, box_min, box_max);
                float alpha = g_temporal.drift.z;
                result = lerp(hist, cur, alpha);
                result_depth = lerp(hist_depth, cur_depth, alpha);
            }
        }
    }
    g_out[coord] = max(result, float4(0.0, 0.0, 0.0, 0.0));
    g_out_depth[coord] = float2(result_depth, cur_class);
}
