// terrain_cdlod_draw.slang — the CDLOD terrain's draw-time resources (R27.2):
// the ParameterBlock the GBuffer (terrain.slang), shadow
// (terrain_shadow.slang) and probe (terrain_cdlod_probe.slang) pipelines read
// the selection and height pages from, and the ICdlodData they read heights
// through. A ParameterBlock is a descriptor set of its own: Slang places it
// after the importing shader's own globals (set 1 under terrain.slang's
// per-tile material set, set 0 in the shadow shader, which has none), and
// TerrainCdlod (src/renderer/terrain_cdlod.cpp) takes the set and every slot
// from reflection (#435).

import terrain_cdlod;
import instancing;

public struct CdlodDrawResources {
    public StructuredBuffer<CdlodFrame>       frame;
    public Texture2D                          pages[CDLOD_MAX_PAGES];
    public StructuredBuffer<CdlodPatch>       patches;
    public StructuredBuffer<CdlodViewOffsets> offsets;
}
public ParameterBlock<CdlodDrawResources> g_cdlod;

public struct DrawData : ICdlodData {
    public CdlodHeader header() { return g_cdlod.frame[0].header; }
    public float2 lod(uint level) { return g_cdlod.frame[0].lod[level]; }
    public uint far_page(uint i) { return g_cdlod.frame[0].far_pages[i]; }
    public int tile_page(uint cell) { return g_cdlod.frame[0].tile_page[cell]; }
    public float tile_presence(uint cell) { return g_cdlod.frame[0].tile_presence[cell]; }
    public CdlodPage page(uint slot) { return g_cdlod.frame[0].pages[slot]; }
    public float texel(uint slot, int2 t) {
        return g_cdlod.pages[NonUniformResourceIndex(slot)].Load(int3(t, 0)).r;
    }
}

// The patch drawn by the current instance of bucket `bucket` in view `view`
// (indirect commands draw with firstInstance 0: InstanceIndex is the index).
public CdlodPatch cdlod_draw_patch(uint view, uint bucket) {
    const uint instance = instance_index();
    const uint first = g_cdlod.offsets[view].offsets[bucket];
    return g_cdlod.patches[view * CDLOD_PATCH_CAPACITY + first + instance];
}
