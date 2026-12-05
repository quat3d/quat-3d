// biome_expand.slang — the biome draw arena's records (ROADMAP R14.4 PR 3,
// engine/renderer/biome_arena.hpp).
//
// The placement pass (biome_place.slang) leaves each placement in the pool as
// 32 bytes (position + scale, rotation). The instanced draw passes read
// InstanceData (lib/instancing.slang: model, cofactor normal matrix, LOD
// history key), one per placement and part of the recipe's model, so each
// placed job is expanded once, when it is placed, into the arena — not every
// frame. One entry per pool chunk of a job and part: `count` placements from
// pool index `src`, written from arena index `dst`; group.y picks the entry,
// group.x the 64-placement run within it.
//
// model = T(position) R(rotation) S(scale) x the part's local matrix, as
// scene::instance_matrix(...) * InstancedMeshPart::local on the CPU; the
// normal columns are sign(det M) * cofactor(M) as make_instance_data builds
// them; the LOD key is slot + 1 / tag (instance_lod.hpp set_lod_key), slot
// `lod_base + i`, or none when the entry's tag is 0.

import instancing;

struct ExpandEntry {
    uint src;      // pool index of the entry's first placement
    uint dst;      // arena index of its first record
    uint count;    // placements (<= 1024)
    uint part;     // index into g_parts
    uint lod_base; // the first placement's history slot
    uint lod_tag;  // the range's tag; 0: no history key
    uint pad0;
    uint pad1;
}

struct ExpandPush {
    uint entry_count;
    uint pad0;
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] ExpandPush pc;

StructuredBuffer<float4>         g_pool;    // per placement: (position, scale), rotation (x, y, z, w)
StructuredBuffer<float4x4>       g_parts;   // each part's local matrix (glm column-major, like InstanceData::model)
StructuredBuffer<ExpandEntry>    g_entries;
RWStructuredBuffer<InstanceData> g_arena;

// T R S as glm builds it (mat4_cast of the quaternion, columns scaled).
float4x4 placement_matrix(float3 p, float s, float4 q) {
    float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    float3 c0 = float3(1.0 - 2.0 * (yy + zz), 2.0 * (xy + wz), 2.0 * (xz - wy)) * s;
    float3 c1 = float3(2.0 * (xy - wz), 1.0 - 2.0 * (xx + zz), 2.0 * (yz + wx)) * s;
    float3 c2 = float3(2.0 * (xz + wy), 2.0 * (yz - wx), 1.0 - 2.0 * (xx + yy)) * s;
    // float4x4(...) takes rows: these are the matrix's rows.
    return float4x4(float4(c0.x, c1.x, c2.x, p.x),
                    float4(c0.y, c1.y, c2.y, p.y),
                    float4(c0.z, c1.z, c2.z, p.z),
                    float4(0.0, 0.0, 0.0, 1.0));
}

[shader("compute")]
[numthreads(64, 1, 1)]
void expand_main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID) {
    if (group.y >= pc.entry_count) return;
    ExpandEntry e = g_entries[group.y];
    uint i = group.x * 64u + thread.x;
    if (i >= e.count) return;
    uint at = e.src + i;
    float4 ps = g_pool[2u * at];
    float4 q = g_pool[2u * at + 1u];
    float4x4 m = mul(placement_matrix(ps.xyz, ps.w, q), g_parts[e.part]);

    // Columns of the upper 3x3, then cofactor columns (b x c, c x a, a x b).
    float3 a = float3(m[0][0], m[1][0], m[2][0]);
    float3 b = float3(m[0][1], m[1][1], m[2][1]);
    float3 c = float3(m[0][2], m[1][2], m[2][2]);
    float3 c0 = cross(b, c);
    float3 c1 = cross(c, a);
    float3 c2 = cross(a, b);
    float sign = dot(a, c0) < 0.0 ? -1.0 : 1.0;

    InstanceData out;
    out.model = m;
    out.normal_c0 = float4(c0 * sign, sign);
    out.normal_c1 = float4(c1 * sign, e.lod_tag != 0u ? float(e.lod_tag) : 0.0);
    out.normal_c2 = float4(c2 * sign, e.lod_tag != 0u ? float(e.lod_base + i + 1u) : 0.0);
    g_arena[e.dst + i] = out;
}
