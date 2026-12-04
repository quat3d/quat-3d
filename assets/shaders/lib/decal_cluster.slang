// decal_cluster.slang — the buffer layout decal_cluster_cull.slang hands to
// decal_cluster_pack.slang (ROADMAP R24.2). CPU reference of the whole stage:
// engine/renderer/decal_clusters.hpp.
//
// g_masks holds, for every cluster, one bit per decal (DECAL_CLUSTER_MASK_WORDS
// words: bit j of word w is decal 32 w + j), then, after all the masks, every
// cluster's untruncated hit count (written by decal_cluster_cull.slang) and
// every cluster's list offset, the exclusive sum of the counts before it
// (decal_cluster_offsets.slang).

// engine::renderer::decal_cluster_mask_words (decal_max_count / 32).
public static const uint DECAL_CLUSTER_MASK_WORDS = 32;

public uint decal_cluster_mask_index(uint cluster, uint word) {
    return cluster * DECAL_CLUSTER_MASK_WORDS + word;
}

public uint decal_cluster_hits_index(uint cluster_total, uint cluster) {
    return cluster_total * DECAL_CLUSTER_MASK_WORDS + cluster;
}

public uint decal_cluster_offset_index(uint cluster_total, uint cluster) {
    return cluster_total * (DECAL_CLUSTER_MASK_WORDS + 1) + cluster;
}
