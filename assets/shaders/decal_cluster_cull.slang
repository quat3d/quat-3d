// decal_cluster_cull.slang — the frame's decals binned into R10.1's light
// clusters for forward-shaded surfaces (ROADMAP R24.2), after decal_cull
// (whose bounds say which decals are visible and how far they fade) and the
// light cull (whose ClusterParams define the froxels).
//
// As light_cull.slang: one thread per cluster; each workgroup streams the
// decals through shared memory in batches of GROUP (each thread moves one
// decal's box into view space once for the whole group), and every thread
// tests the batch against its cluster's view-space AABB. The test is the
// separating-axis test of a parallelepiped against a box (Gottschalk et al.
// 1996; Ericson 2005, 4.4.1): the three view axes, the decal's three face
// normals and the nine cross products of its edges with the view axes. The
// output is the same compact (offset, count) grid + index list, counted
// first, reserved with one atomic, then written in ascending decal order —
// the decals' draw order. CPU reference: engine/renderer/decal_clusters.hpp.

import clustered_lights;
import decal;

static const uint GROUP = 64;

ConstantBuffer<ClusterParams>    g_params;
ConstantBuffer<DecalFrame>       g_frame;
StructuredBuffer<DecalGpu>       g_decals;
StructuredBuffer<DecalBoundsGpu> g_bounds;
RWStructuredBuffer<uint2>        g_grid;    // per cluster: offset, count
RWStructuredBuffer<uint>         g_indices; // decal indices
RWStructuredBuffer<uint>         g_counter; // [0] = indices requested

// One decal's box in view space: centre (w = 1 when it is visible, 0 when
// it bins nowhere) and its three full edge vectors.
groupshared float4 s_centre[GROUP];
groupshared float4 s_e0[GROUP];
groupshared float4 s_e1[GROUP];
groupshared float4 s_e2[GROUP];

float3 box_column(DecalGpu d, uint c) {
    return float3(d.box_to_world[0][c], d.box_to_world[1][c], d.box_to_world[2][c]);
}

void load_batch(ClusterParams p, uint base, uint local, uint count) {
    const uint i = base + local;
    float4 centre = float4(0.0, 0.0, 0.0, 0.0);
    float3 e0 = float3(0.0, 0.0, 0.0);
    float3 e1 = float3(0.0, 0.0, 0.0);
    float3 e2 = float3(0.0, 0.0, 0.0);
    if (i < count) {
        const DecalGpu d = g_decals[i];
        const DecalBoundsGpu b = g_bounds[i];
        const bool live = b.rect.x <= b.rect.z && b.rect.y <= b.rect.w && b.depth.z > 0.0;
        const float3 c = float3(d.box_to_world[0].w, d.box_to_world[1].w, d.box_to_world[2].w);
        centre = float4(cluster_mul(p.view, float4(c, 1.0)).xyz, live ? 1.0 : 0.0);
        e0 = cluster_mul(p.view, float4(box_column(d, 0), 0.0)).xyz;
        e1 = cluster_mul(p.view, float4(box_column(d, 1), 0.0)).xyz;
        e2 = cluster_mul(p.view, float4(box_column(d, 2), 0.0)).xyz;
    }
    s_centre[local] = centre;
    s_e0[local] = float4(e0, 0.0);
    s_e1[local] = float4(e1, 0.0);
    s_e2[local] = float4(e2, 0.0);
}

// The gap between the two projections on unit axis l (> 0: separated).
float gap_on(float3 l, float3 delta, float3 half_size, float3 e0, float3 e1, float3 e2) {
    const float aabb_r = dot(half_size, abs(l));
    const float box_r = 0.5 * (abs(dot(e0, l)) + abs(dot(e1, l)) + abs(dot(e2, l)));
    return abs(dot(delta, l)) - aabb_r - box_r;
}

// Folds axis `a` into the running separation (skipped when degenerate).
float axis_gap(float best, float3 a, float3 delta, float3 half_size, float3 e0, float3 e1,
               float3 e2) {
    const float len2 = dot(a, a);
    if (!(len2 > 1e-20)) {
        return best;
    }
    return max(best, gap_on(a * rsqrt(len2), delta, half_size, e0, e1, e2));
}

// Cross products of edge e with the three view axes.
float edge_gaps(float best, float3 e, float3 delta, float3 half_size, float3 e0, float3 e1,
                float3 e2) {
    const float min_len2 = 1e-10 * dot(e, e);
    const float3 cx = float3(0.0, e.z, -e.y);  // cross(e, x)
    const float3 cy = float3(-e.z, 0.0, e.x);  // cross(e, y)
    const float3 cz = float3(e.y, -e.x, 0.0);  // cross(e, z)
    if (dot(cx, cx) > min_len2) {
        best = axis_gap(best, cx, delta, half_size, e0, e1, e2);
    }
    if (dot(cy, cy) > min_len2) {
        best = axis_gap(best, cy, delta, half_size, e0, e1, e2);
    }
    if (dot(cz, cz) > min_len2) {
        best = axis_gap(best, cz, delta, half_size, e0, e1, e2);
    }
    return best;
}

// Whether shared decal j overlaps the cluster box.
bool overlaps(uint j, float3 box_min, float3 box_max) {
    const float4 c = s_centre[j];
    if (c.w == 0.0) {
        return false;
    }
    const float3 e0 = s_e0[j].xyz;
    const float3 e1 = s_e1[j].xyz;
    const float3 e2 = s_e2[j].xyz;
    const float3 half_size = (box_max - box_min) * 0.5;
    const float3 delta = c.xyz - (box_max + box_min) * 0.5;
    // The view axes first: the decal's view-space AABB, the cheap reject.
    const float3 box_r = 0.5 * (abs(e0) + abs(e1) + abs(e2));
    const float3 d = abs(delta) - half_size - box_r;
    float best = max(d.x, max(d.y, d.z));
    if (best > 0.0) {
        return false;
    }
    best = axis_gap(best, cross(e1, e2), delta, half_size, e0, e1, e2);
    best = axis_gap(best, cross(e2, e0), delta, half_size, e0, e1, e2);
    best = axis_gap(best, cross(e0, e1), delta, half_size, e0, e1, e2);
    if (best > 0.0) {
        return false;
    }
    best = edge_gaps(best, e0, delta, half_size, e0, e1, e2);
    best = edge_gaps(best, e1, delta, half_size, e0, e1, e2);
    best = edge_gaps(best, e2, delta, half_size, e0, e1, e2);
    return best <= 0.0;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID, uint local : SV_GroupIndex) {
    const ClusterParams p = g_params;
    const uint cluster_total = p.dims.x * p.dims.y * p.dims.z;
    const uint cluster = tid.x;
    const bool active = cluster < cluster_total;
    const uint count = uint(g_frame.extent.z);

    float3 box_min = float3(0.0, 0.0, 0.0);
    float3 box_max = float3(0.0, 0.0, 0.0);
    if (active) {
        const uint3 c = uint3(cluster % p.dims.x, (cluster / p.dims.x) % p.dims.y,
                              cluster / (p.dims.x * p.dims.y));
        cluster_aabb(p, c, box_min, box_max);
    }

    // Pass 1: count. Every thread loads (inactive ones too) so the barriers
    // stay uniform across the group.
    uint hits = 0;
    for (uint base = 0; base < count; base += GROUP) {
        load_batch(p, base, local, count);
        GroupMemoryBarrierWithGroupSync();
        const uint n = min(GROUP, count - base);
        if (active) {
            for (uint j = 0; j < n; ++j) {
                if (overlaps(j, box_min, box_max)) {
                    ++hits;
                }
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }

    uint offset = 0;
    if (active && hits > 0) {
        InterlockedAdd(g_counter[0], hits, offset);
    }
    // The list holds as many indices as the bound buffer
    // (engine::renderer::max_cluster_decal_indices): its length is read from
    // the buffer, so no constant here can drift from the C++ allocation.
    uint capacity = 0;
    uint stride = 0;
    g_indices.GetDimensions(capacity, stride);
    const uint stored = offset >= capacity ? 0 : min(hits, capacity - offset);

    // Pass 2: write the indices in ascending (draw) order.
    uint written = 0;
    for (uint base = 0; base < count; base += GROUP) {
        load_batch(p, base, local, count);
        GroupMemoryBarrierWithGroupSync();
        const uint n = min(GROUP, count - base);
        for (uint j = 0; j < n && written < stored; ++j) {
            if (overlaps(j, box_min, box_max)) {
                g_indices[offset + written] = base + j;
                ++written;
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (active) {
        g_grid[cluster] = uint2(offset, stored);
    }
}
