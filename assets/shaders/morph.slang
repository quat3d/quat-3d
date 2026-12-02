// morph.slang — morph-target (blend shape) compute pass (#302).
//
// glTF 2.0 3.7.2.2: a morphed vertex is its base attributes plus the
// weighted sum of the targets' deltas,
//   p = p0 + sum_t w_t * dp_t   (normals and tangents likewise),
// with the directions renormalized. The deltas are stored sparse, grouped
// by vertex (asset::MorphDelta, MeshAsset::morph_offsets), so each thread
// gathers only the targets that move its vertex: no atomics, and work
// proportional to the non-zero deltas. The output has asset::Vertex's
// layout, so the skinning pass and the mesh passes read it unchanged.
//
// Velocity (R11): when write_previous is set, the position is also morphed
// with last frame's weights (g_prev_weights) into g_prev_positions (one
// float4 per vertex): the skinning pass skins those for a skinned mesh, the
// GBuffer reads them directly otherwise.

ByteAddressBuffer   g_vertices_in;
ByteAddressBuffer   g_offsets;
ByteAddressBuffer   g_deltas;
ByteAddressBuffer   g_weights;
ByteAddressBuffer   g_prev_weights;
RWByteAddressBuffer g_vertices_out;
RWByteAddressBuffer g_prev_positions;

struct PushConstants {
    uint vertex_count;
    uint target_count;   // weights in g_weights / g_prev_weights
    uint write_previous; // 1: also morph with g_prev_weights into g_prev_positions
    uint delta_count;    // deltas in g_deltas (offsets are clamped to it)
}
[[vk::push_constant]] PushConstants pc;

static const uint VTX_STRIDE   = 48; // asset::Vertex (pos12 + normal12 + uv8 + tangent16)
static const uint DELTA_STRIDE = 40; // asset::MorphDelta (target4 + pos12 + normal12 + tangent12)
static const uint PREV_STRIDE  = 16; // float4 previous position

float weight_of(ByteAddressBuffer weights, uint target) {
    return target < pc.target_count ? asfloat(weights.Load(target * 4)) : 0.0;
}

float3 renormalize(float3 v, float3 fallback) {
    const float len2 = dot(v, v);
    return len2 > 1e-20 ? v * rsqrt(len2) : fallback;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    const uint i = tid.x;
    if (i >= pc.vertex_count) {
        return;
    }

    const uint vbase = i * VTX_STRIDE;
    const float3 pos = g_vertices_in.Load<float3>(vbase + 0);
    const float3 nrm = g_vertices_in.Load<float3>(vbase + 12);
    const float2 uv  = g_vertices_in.Load<float2>(vbase + 24);
    const float4 tan = g_vertices_in.Load<float4>(vbase + 32);

    // Malformed offsets cannot read past the deltas (the loader builds them
    // ascending; this only bounds the loop).
    const uint first = min(g_offsets.Load(i * 4), pc.delta_count);
    const uint last  = min(g_offsets.Load((i + 1) * 4), pc.delta_count);

    float3 p  = pos;
    float3 n  = nrm;
    float3 t  = tan.xyz;
    float3 pp = pos;
    const bool previous = pc.write_previous != 0;
    for (uint k = first; k < last; ++k) {
        const uint dbase  = k * DELTA_STRIDE;
        const uint target = g_deltas.Load(dbase + 0);
        const float3 dp = g_deltas.Load<float3>(dbase + 4);
        const float w = weight_of(g_weights, target);
        p += w * dp;
        n += w * g_deltas.Load<float3>(dbase + 16);
        t += w * g_deltas.Load<float3>(dbase + 28);
        if (previous) pp += weight_of(g_prev_weights, target) * dp;
    }

    g_vertices_out.Store<float3>(vbase + 0, p);
    g_vertices_out.Store<float3>(vbase + 12, renormalize(n, nrm));
    g_vertices_out.Store<float2>(vbase + 24, uv);
    g_vertices_out.Store<float4>(vbase + 32, float4(renormalize(t, tan.xyz), tan.w));
    if (previous) {
        g_prev_positions.Store<float4>(i * PREV_STRIDE, float4(pp, 1.0));
    }
}
