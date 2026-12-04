// decal_cluster_offsets.slang — every cluster's offset into the decal index
// list (ROADMAP R24.2): the exclusive prefix sum of decal_cluster_cull.slang's
// untruncated hit counts, in cluster order, so the lists (and what overflows
// the capacity) never depend on the order the GPU ran anything in.
//
// One workgroup: each thread sums a contiguous run of clusters, the runs'
// sums are scanned in shared memory (the log-step inclusive scan of Hillis and
// Steele, "Data Parallel Algorithms", CACM 29(12), 1986), and each thread
// writes its run's offsets. Linear in the cluster count, a few thousand adds.
// CPU reference: pack_cluster_decal_lists in engine/renderer/decal_clusters.hpp.

import clustered_lights;
import decal_cluster;

static const uint GROUP = 64;

ConstantBuffer<ClusterParams> g_params;
RWStructuredBuffer<uint>      g_masks; // see lib/decal_cluster.slang

groupshared uint s_scan[GROUP];

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint local : SV_GroupIndex) {
    const ClusterParams p = g_params;
    const uint total = p.dims.x * p.dims.y * p.dims.z;
    const uint run = (total + GROUP - 1) / GROUP;
    const uint begin = min(local * run, total);
    const uint end = min(begin + run, total);

    uint sum = 0;
    for (uint c = begin; c < end; ++c) {
        sum += g_masks[decal_cluster_hits_index(total, c)];
    }
    s_scan[local] = sum;
    GroupMemoryBarrierWithGroupSync();
    for (uint step = 1; step < GROUP; step <<= 1) {
        const uint add = local >= step ? s_scan[local - step] : 0;
        GroupMemoryBarrierWithGroupSync();
        s_scan[local] += add;
        GroupMemoryBarrierWithGroupSync();
    }

    uint offset = s_scan[local] - sum;
    for (uint c = begin; c < end; ++c) {
        g_masks[decal_cluster_offset_index(total, c)] = offset;
        offset += g_masks[decal_cluster_hits_index(total, c)];
    }
}
