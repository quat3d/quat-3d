// biome_place_probe.slang — evaluates lib/biome_common.slang over a lattice
// range of one recipe on buffer-backed tiles, so GpuBiomePlace can compare
// the GPU's candidates, decisions and placements with the CPU reference
// (src/scene/biome_place.cpp) bit for bit. Loaded with strict float, like
// the biome placement pass.
//
// Output, three float4 per lattice cell (cell i = x + z * nx of the range):
//   0: (status, xz.x, xz.y, 0)  status: 0 not on the home tile, 1 rejected by
//      its rules, 2 placed, 3 suppressed by competition, 4 pending
//   1: (position, scale)        placed only
//   2: rotation (x, y, z, w)    placed only

import biome_common;

// One tile: a Heightmap at world `origin`, its texels in g_heights /
// g_fields from `heights_offset` / `fields_offset`.
struct ProbeTile {
    float3 origin;
    float  size;
    float  inv_texel;
    float  texel;
    int    top;
    uint   has_fields;
    uint   heights_offset;
    uint   fields_offset;
    uint   pad0;
    uint   pad1;
};

struct ProbePush {
    uint seed;
    uint recipe;
    uint recipe_count;
    uint tile_count;
    uint home;
    int  x0;
    int  z0;
    uint nx;
    uint nz;
    uint pad0;
    uint pad1;
    uint pad2;
};
[[vk::push_constant]] ProbePush pc;

StructuredBuffer<BiomeRecipeGpu> g_recipes;
StructuredBuffer<ProbeTile>      g_tiles;
StructuredBuffer<float>          g_heights;
StructuredBuffer<float4>         g_fields;
RWStructuredBuffer<float4>       g_out;

BiomeTile tile_of(ProbeTile p) {
    BiomeTile t;
    t.origin = p.origin;
    t.size = p.size;
    t.inv_texel = p.inv_texel;
    t.texel = p.texel;
    t.top = p.top;
    t.has_fields = p.has_fields;
    return t;
}

struct BufferTiles : IBiomeTiles {
    bool owner(float2 xz, out BiomeTile tile, out uint slot) {
        for (uint i = 0u; i < pc.tile_count; ++i) {
            const ProbeTile p = g_tiles[i];
            const float2 lo = float2(p.origin.x, p.origin.z);
            const float2 hi = lo + float2(p.size, p.size);
            if (xz.x >= lo.x && xz.x < hi.x && xz.y >= lo.y && xz.y < hi.y) {
                tile = tile_of(p);
                slot = i;
                return true;
            }
        }
        tile = tile_of(g_tiles[0]);
        slot = 0u;
        return false;
    }
    float height_texel(uint slot, int x, int z) {
        const ProbeTile p = g_tiles[slot];
        return g_heights[p.heights_offset + uint(z) * uint(p.top + 1) + uint(x)];
    }
    float4 field_texel(uint slot, int x, int z) {
        const ProbeTile p = g_tiles[slot];
        return g_fields[p.fields_offset + uint(z) * uint(p.top + 1) + uint(x)];
    }
};

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 id : SV_DispatchThreadID) {
    const uint i = id.x;
    if (i >= pc.nx * pc.nz) return;
    const BiomeRecipeGpu r = g_recipes[pc.recipe];
    const int ix = pc.x0 + int(i % pc.nx);
    const int iz = pc.z0 + int(i / pc.nx);
    const BiomeCandidate c = biome_candidate(pc.seed, r, ix, iz);
    BufferTiles tiles;
    BiomeTile t;
    uint slot;
    float status = 0.0;
    float4 placed = float4(0.0);
    float4 rotation = float4(0.0);
    if (tiles.owner(c.xz, t, slot) && slot == pc.home) {
        const BiomeGroundSample g = biome_sample_ground(tiles, slot, t, c.xz);
        const float w = biome_weight(r, pc.seed, c.xz, g);
        status = 1.0;
        if (biome_unit(c.hash.z) < w) {
            const uint verdict = biome_contest(tiles, g_recipes, pc.recipe_count, pc.seed, pc.recipe, c.xz);
            if (verdict == BIOME_BEATEN) {
                status = 3.0;
            } else if (verdict == BIOME_PENDING) {
                status = 4.0;
            } else {
                status = 2.0;
                const BiomePlacementGpu p = biome_placement(r, c.hash, float3(c.xz.x, g.height, c.xz.y), g.normal);
                placed = float4(p.position, p.scale);
                rotation = p.rotation;
            }
        }
    }
    g_out[3u * i] = float4(status, c.xz.x, c.xz.y, 0.0);
    g_out[3u * i + 1u] = placed;
    g_out[3u * i + 2u] = rotation;
}
