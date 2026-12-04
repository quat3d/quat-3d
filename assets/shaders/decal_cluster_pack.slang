// decal_cluster_pack.slang — the compact cluster -> decal lists of R24.2's
// clustered decals, from decal_cluster_cull.slang's per-cluster bit masks.
//
// A cluster's offset is the sum of every earlier cluster's untruncated hit
// count (decal_cluster_offsets.slang), so the lists lie in cluster order
// whatever order the GPU runs the groups in. Past the index capacity (the
// bound buffer's length) the first clusters in that order keep their lists, a
// cluster that straddles it keeps a prefix, and the rest are empty — the same
// clusters every frame, unlike a counter that clusters race to bump.
// CPU reference: pack_cluster_decal_lists in engine/renderer/decal_clusters.hpp.

import clustered_lights;
import decal;
import decal_cluster;

ConstantBuffer<ClusterParams> g_params;
ConstantBuffer<DecalFrame>    g_frame;
StructuredBuffer<uint>        g_masks;   // see lib/decal_cluster.slang
RWStructuredBuffer<uint2>     g_grid;    // per cluster: offset, count
RWStructuredBuffer<uint>      g_indices; // decal indices

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    const ClusterParams p = g_params;
    const uint cluster_total = p.dims.x * p.dims.y * p.dims.z;
    const uint cluster = tid.x;
    if (cluster >= cluster_total) {
        return;
    }
    const uint count = min(uint(g_frame.extent.z), DECAL_CLUSTER_MASK_WORDS * 32);
    const uint hits = g_masks[decal_cluster_hits_index(cluster_total, cluster)];
    const uint offset = g_masks[decal_cluster_offset_index(cluster_total, cluster)];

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
