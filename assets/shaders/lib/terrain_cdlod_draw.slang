// terrain_cdlod_draw.slang — the CDLOD terrain's draw-time resources (R26.2):
// descriptor set 1 of the GBuffer (terrain.slang) and shadow
// (terrain_shadow.slang) pipelines, and the ICdlodData both read heights
// through. Set 0 stays the per-tile material set (one per bucket).
// TerrainCdlod (src/renderer/terrain_cdlod.cpp) checks these slots against
// reflection.

import terrain_cdlod;
import instancing;

[[vk::binding(0, 1)]] public StructuredBuffer<CdlodFrame>      g_cdlod_frame;
[[vk::binding(1, 1)]] public Texture2D                         g_cdlod_pages[CDLOD_MAX_PAGES];
[[vk::binding(2, 1)]] public StructuredBuffer<CdlodPatch>      g_cdlod_patches;
[[vk::binding(3, 1)]] public StructuredBuffer<CdlodViewOffsets> g_cdlod_offsets;

public struct DrawData : ICdlodData {
    public CdlodHeader header() { return g_cdlod_frame[0].header; }
    public float2 lod(uint level) { return g_cdlod_frame[0].lod[level]; }
    public uint far_page(uint i) { return g_cdlod_frame[0].far_pages[i]; }
    public int tile_page(uint cell) { return g_cdlod_frame[0].tile_page[cell]; }
    public float tile_presence(uint cell) { return g_cdlod_frame[0].tile_presence[cell]; }
    public CdlodPage page(uint slot) { return g_cdlod_frame[0].pages[slot]; }
    public float texel(uint slot, int2 t) {
        return g_cdlod_pages[NonUniformResourceIndex(slot)].Load(int3(t, 0)).r;
    }
}

// The patch drawn by the current instance of bucket `bucket` in view `view`
// (indirect commands draw with firstInstance 0: InstanceIndex is the index).
public CdlodPatch cdlod_draw_patch(uint view, uint bucket) {
    const uint instance = instance_index();
    const uint first = g_cdlod_offsets[view].offsets[bucket];
    return g_cdlod_patches[view * CDLOD_PATCH_CAPACITY + first + instance];
}
