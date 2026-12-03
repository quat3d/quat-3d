// Interaction foam map (ROADMAP R16.3): one frame of the world-space foam
// floating hulls leave, new = max(previous * decay, stamps). Mirrors
// engine::water::wake_foam_update (src/water/wake_foam.cpp) expression for
// expression: the CPU packs every reciprocal (no division here), texel
// centres come from integer lattice indices, and the window moves by whole
// texels, reading 0 where last frame's window did not reach. A texel tests
// only the hulls binned to its tile (engine::water::bin_wake_bodies: a
// superset of those whose bounds hold it), which gives the same max.

// engine::water::WakeSegmentGpu: a.xy, (b - a).xy; 1/|b - a|^2, 1/w^2, intensity.
struct WakeSegment {
    float4 ad;
    float4 k;
};
// engine::water::WakeBodyGpu: the stamps' xz bounds (min, max); first, count.
struct WakeBody {
    float4 bounds;
    uint4  range;
};
// engine::renderer::OceanWakeGpu (push constants, 48 bytes).
struct OceanWake {
    int4   window; // xy this window's lower-left texel, zw shift to last frame's (origin - previous)
    uint4  info;   // x N, y tiles per side, z tile size in texels, w 1 when stamping
    float4 params; // x texel size m, y decay e^{-dt / tau}
};

[[vk::push_constant]] ConstantBuffer<OceanWake> g_push;
StructuredBuffer<WakeSegment> g_segments;
StructuredBuffer<WakeBody>    g_bodies;
StructuredBuffer<uint2>       g_tiles;       // per tile: first entry, count (engine::water::WakeTiles)
StructuredBuffer<uint>        g_tile_bodies; // body indices, per tile
[format("r32f")] RWTexture2D<float> g_previous;
[format("r32f")] RWTexture2D<float> g_foam;

float stamp_at(float2 p, uint2 tile) {
    float best = 0.0;
    for (uint e = tile.x; e < tile.x + tile.y; ++e) {
        WakeBody body = g_bodies[g_tile_bodies[e]];
        if (p.x < body.bounds.x || p.y < body.bounds.y || p.x > body.bounds.z || p.y > body.bounds.w) continue;
        for (uint s = body.range.x; s < body.range.x + body.range.y; ++s) {
            WakeSegment g = g_segments[s];
            float2 rel = p - g.ad.xy;
            float2 d = g.ad.zw;
            float t = clamp(dot(rel, d) * g.k.x, 0.0, 1.0);
            float2 q = rel - d * t;
            float f = 1.0 - dot(q, q) * g.k.y;
            if (f > 0.0) best = max(best, g.k.z * f);
        }
    }
    return best;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 id : SV_DispatchThreadID) {
    uint n = g_push.info.x;
    if (id.x >= n || id.y >= n) return;
    // The same world texel in last frame's window, or 0 outside it.
    int2 src = int2(id.xy) + g_push.window.zw;
    float prev = 0.0;
    if (src.x >= 0 && src.y >= 0 && src.x < int(n) && src.y < int(n)) prev = g_previous[uint2(src)];
    int2 texel = g_push.window.xy + int2(id.xy);
    float2 p = (float2(texel) + 0.5) * g_push.params.x;
    float stamp = 0.0;
    if (g_push.info.w != 0u) {
        uint2 t = id.xy / g_push.info.z;
        stamp = stamp_at(p, g_tiles[t.y * g_push.info.y + t.x]);
    }
    g_foam[id.xy] = max(prev * g_push.params.y, stamp);
}
