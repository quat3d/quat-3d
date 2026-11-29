// terrain_bounds.slang — min/max pyramid of one CDLOD height page (R27.2).
//
// Two dispatches per page. cells_main: one thread per level-0 cell (64x64
// cells, 8x8 workgroups), cell (i, j) the min / max of the texels
// [i B, (i+1) B] x [j B, (j+1) B] (B = cell_texels, shared boundaries,
// clamped to the page; cells past it are empty), so a 1025² page's 1.1 M
// texel reads spread over 64 workgroups instead of one. reduce_main: one
// workgroup, six 2x2 reductions down to 1x1 (5461 entries in all).
// Selection (terrain_lod_select.slang) bounds node boxes with it. CPU
// reference: build_page_bounds (height_pages.cpp); min and max are exact, so
// the two agree bit for bit.

import terrain_cdlod;

static const uint CELLS = 64;
static const uint REDUCE_GROUP = 256;
static const float FLT_BIG = 3.402823e38;

struct PushConstants {
    uint slot;          // page in g_pages (dynamically uniform: one page per dispatch)
    uint resolution;
    uint cell_texels;
    uint bounds_offset; // float2 entries
}
[[vk::push_constant]] PushConstants pc;

Texture2D                g_pages[CDLOD_MAX_PAGES]; // R32F heights
RWStructuredBuffer<float2> g_bounds;

[shader("compute")]
[numthreads(8, 8, 1)]
void cells_main(uint3 id : SV_DispatchThreadID) {
    const uint i = id.x;
    const uint j = id.y;
    if (i >= CELLS || j >= CELLS) return;
    const uint last = pc.resolution - 1;
    const uint b = pc.cell_texels;
    float2 mm = float2(FLT_BIG, -FLT_BIG);
    const uint x0 = i * b;
    const uint z0 = j * b;
    if (x0 <= last && z0 <= last) {
        const uint x1 = min(x0 + b, last);
        const uint z1 = min(z0 + b, last);
        for (uint z = z0; z <= z1; ++z) {
            for (uint x = x0; x <= x1; ++x) {
                const float h = g_pages[pc.slot].Load(int3(x, z, 0)).r;
                mm = float2(min(mm.x, h), max(mm.y, h));
            }
        }
    }
    g_bounds[pc.bounds_offset + j * CELLS + i] = mm;
}

[shader("compute")]
[numthreads(REDUCE_GROUP, 1, 1)]
void reduce_main(uint3 local : SV_GroupThreadID) {
    const uint tid = local.x;
    uint src = 0;
    uint dst = CELLS * CELLS;
    for (uint level = 1; level < 7; ++level) {
        if (level > 1) DeviceMemoryBarrierWithGroupSync();
        const uint n = CELLS >> level;
        for (uint c = tid; c < n * n; c += REDUCE_GROUP) {
            const uint i = c % n;
            const uint j = c / n;
            const uint w = n * 2;
            const float2 a = g_bounds[pc.bounds_offset + src + (2 * j) * w + 2 * i];
            const float2 bb = g_bounds[pc.bounds_offset + src + (2 * j) * w + 2 * i + 1];
            const float2 cc = g_bounds[pc.bounds_offset + src + (2 * j + 1) * w + 2 * i];
            const float2 dd = g_bounds[pc.bounds_offset + src + (2 * j + 1) * w + 2 * i + 1];
            g_bounds[pc.bounds_offset + dst + c] =
                float2(min(min(a.x, bb.x), min(cc.x, dd.x)), max(max(a.y, bb.y), max(cc.y, dd.y)));
        }
        src = dst;
        dst += n * n;
    }
}
