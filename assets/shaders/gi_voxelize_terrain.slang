// gi_voxelize_terrain.slang — voxelises one terrain height tile into the
// tier-0 GI voxel scene's accumulation buffer (R15.1).
//
// One thread per voxel column (x, z) of the tile inside the volume. The
// surface's height range over the column's footprint (its corners and
// centre, sampled the way the terrain renders: TerrainHeightTile's uv
// convention, bilinear, clamped) marks the voxels it passes through, plus
// one below so steep slopes stay watertight; the normal comes from the
// height gradient. Terrain albedo is the volume's terrain_albedo.
//
// R15.2: one dispatch per (tile, level, clip box) over the box's columns;
// each builds only the voxels its box owns (voxel_clip_owner), from
// absolute voxel coordinates (as gi_voxelize.slang).

import gi_voxels;

static const uint GI_TERRAIN_TILES = 16;

// Mirrors TerrainVoxelizePush in voxel_scene.cpp (48 bytes).
struct TerrainVoxelizePush {
    float2 origin_xz; // world XZ of the tile's minimum corner
    float  size_m;    // world extent of one side
    float  base_y;    // added to every height
    int2   first;     // first voxel column (x, z) this dispatch covers
    uint2  count;     // columns along x, z
    uint   tile;      // index into g_heights
    uint   level; // the voxel cascade level this dispatch fills
    uint   clip;  // the clip box this dispatch builds (VoxelSceneConstants.clip_lo/hi)
    uint   pad;
}
[[vk::push_constant]] TerrainVoxelizePush pc;

ConstantBuffer<VoxelCascadeConstants> g_voxels;
RWByteAddressBuffer                 g_accum;
Texture2D<float>                    g_heights[GI_TERRAIN_TILES];
SamplerState                        g_sampler; // linear, clamp to edge

float height_at(float2 xz) {
    float2 uv = (xz - pc.origin_xz) / pc.size_m;
    return g_heights[pc.tile].SampleLevel(g_sampler, uv, 0.0) + pc.base_y;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= pc.count.x || tid.y >= pc.count.y) return;
    VoxelSceneConstants v = g_voxels.levels[pc.level];
    float vs = v.voxel.x;
    int2 col = pc.first + int2(tid.xy);
    float2 c0 = float2(v.base.xz + col) * vs;
    float2 centre = c0 + 0.5 * vs;
    // Only the part of the column the tile covers.
    if (any(centre < pc.origin_xz) || any(centre >= pc.origin_xz + pc.size_m)) return;
    float h00 = height_at(c0);
    float h10 = height_at(c0 + float2(vs, 0.0));
    float h01 = height_at(c0 + float2(0.0, vs));
    float h11 = height_at(c0 + float2(vs, vs));
    float hc = height_at(centre);
    float hmin = min(min(min(h00, h10), min(h01, h11)), hc);
    float hmax = max(max(max(h00, h10), max(h01, h11)), hc);
    float dx = (h10 + h11 - h00 - h01) * 0.5 / vs;
    float dz = (h01 + h11 - h00 - h10) * 0.5 / vs;
    float3 n = normalize(float3(-dx, 1.0, -dz));
    // Clamped in float (one voxel beyond the box) before the int conversion.
    int4 clo = v.clip_lo[pc.clip];
    int4 chi = v.clip_hi[pc.clip];
    float fbase = float(v.base.y);
    int y0 = max(int(clamp(floor(hmin * v.voxel.y) - fbase - 1.0, float(clo.y) - 1.0,
                           float(chi.y) + 1.0)),
                 clo.y);
    int y1 = min(int(clamp(floor(hmax * v.voxel.y) - fbase, float(clo.y) - 1.0, float(chi.y) + 1.0)),
                 chi.y);
    for (int y = y0; y <= y1; ++y) {
        int3 cell = int3(col.x, y, col.y);
        if (voxel_clip_owner(v, cell) != int(pc.clip)) continue; // an earlier box builds it
        // The surface point: the height at the column's centre.
        float3 corner = voxel_corner(v, cell);
        float3 surface = float3(centre.x, hc, centre.y);
        // The surface box: the column's heights within this voxel.
        float box_lo = saturate((hmin - corner.y) * v.voxel.y);
        float box_hi = saturate((hmax - corner.y) * v.voxel.y);
        voxel_accumulate(g_accum, v, cell, v.terrain_albedo.rgb, n,
                         float3(0.0, 0.0, 0.0), (surface - corner) * v.voxel.y,
                         float3(0.0, box_lo, 0.0), float3(1.0, max(box_lo, box_hi), 1.0));
    }
}
