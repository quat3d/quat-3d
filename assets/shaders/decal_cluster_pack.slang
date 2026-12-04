// decal_cluster_pack.slang — the compact cluster -> decal lists of R24.2's
// clustered decals, from decal_cluster_cull.slang's per-cluster bit masks.
//
// A cluster's offset is the sum of every earlier cluster's untruncated hit
// count: each workgroup (64 consecutive clusters) adds up the counts before
// its first cluster and scans its own, so the lists lie in cluster order
// whatever order the GPU runs the groups in. Past the index capacity (the
// bound buffer's length) the first clusters in that order keep their lists, a
// cluster that straddles it keeps a prefix, and the rest are empty — the same
// clusters every frame, unlike a counter that clusters race to bump.
// The scan within a group is the log-step inclusive scan of Hillis and Steele,
// "Data Parallel Algorithms", CACM 29(12), 1986.
// CPU reference: pack_cluster_decal_lists in engine/renderer/decal_clusters.hpp.

import clustered_lights;
import decal;
import decal_cluster;

static const uint GROUP = 64;

ConstantBuffer<ClusterParams> g_params;
ConstantBuffer<DecalFrame>    g_frame;
StructuredBuffer<uint>        g_masks;   // see lib/decal_cluster.slang
RWStructuredBuffer<uint2>     g_grid;    // per cluster: offset, count
RWStructuredBuffer<uint>      g_indices; // decal indices

groupshared uint s_scan[GROUP];

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID, uint3 group : SV_GroupID,
                  uint local : SV_GroupIndex) {
    const ClusterParams p = g_params;
    const uint cluster_total = p.dims.x * p.dims.y * p.dims.z;
    const uint cluster = tid.x;
    const bool active = cluster < cluster_total;
    const uint count = min(uint(g_frame.extent.z), DECAL_CLUSTER_MASK_WORDS * 32);

    const uint hits = active ? g_masks[decal_cluster_hits_index(cluster_total, cluster)] : 0;

    // The counts of every cluster before this group's first, summed by the
    // group (strided partial sums, then a tree reduction).
    uint before = 0;
    for (uint c = local; c < group.x * GROUP; c += GROUP) {
        before += g_masks[decal_cluster_hits_index(cluster_total, c)];
    }
    s_scan[local] = before;
    GroupMemoryBarrierWithGroupSync();
    for (uint stride = GROUP / 2; stride > 0; stride >>= 1) {
        if (local < stride) {
            s_scan[local] += s_scan[local + stride];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    const uint group_offset = s_scan[0];
    GroupMemoryBarrierWithGroupSync();

    // Inclusive scan of this group's counts (Hillis-Steele).
    s_scan[local] = hits;
    GroupMemoryBarrierWithGroupSync();
    for (uint step = 1; step < GROUP; step <<= 1) {
        const uint add = local >= step ? s_scan[local - step] : 0;
        GroupMemoryBarrierWithGroupSync();
        s_scan[local] += add;
        GroupMemoryBarrierWithGroupSync();
    }
    const uint offset = group_offset + s_scan[local] - hits;

    if (!active) {
        return;
    }
    // The list holds as many indices as the bound buffer
    // (engine::renderer::max_cluster_decal_indices): its length is read from
    // the buffer, so no constant here can drift from the C++ allocation.
    uint capacity = 0;
    uint stride_bytes = 0;
    g_indices.GetDimensions(capacity, stride_bytes);
    const uint stored = offset >= capacity ? 0 : min(hits, capacity - offset);

    // The set bits in ascending order: the decals' draw order.
    uint written = 0;
    const uint words = (count + 31) / 32;
    for (uint w = 0; w < words && written < stored; ++w) {
        uint bits = g_masks[decal_cluster_mask_index(cluster, w)];
        while (bits != 0 && written < stored) {
            g_indices[offset + written] = w * 32 + firstbitlow(bits);
            ++written;
            bits &= bits - 1;
        }
    }
    g_grid[cluster] = uint2(offset, stored);
}
