// terrain_vista_block.slang — vista erosion blocks on the GPU (ROADMAP R26.1).
//
// A block (terrain::vista_block_layout: a square centred on a tile corner)
// is eroded by terrain_synth.slang's grid-erosion and talus-relaxation
// kernels over the same buffers; this shader brackets them:
//
//   vista_block_init   the refined base (terrain_vista_common.slang
//                      vista_height) -> g_height; zeroes the simulation state
//   vista_block_store  eroded heights (the relaxed field, or heights plus the
//                      sediment still in suspension) and the water depth ->
//                      g_block (float2 per texel), which the tiles around the
//                      block's centre read (terrain_vista_compose.slang)
//
// The CPU reference is src/terrain/vista_blocks.cpp (+ grid_erosion.cpp).

import terrain_noise;
import terrain_vista_common;

// Mirrors TerrainVistaSynth's BlockUniforms (std140).
struct BlockParams {
    VistaShapeGpu shape;
    int4          block; // centre lattice x, z; block resolution; half
};

struct Push {
    uint cur;     // vista_block_store: sediment half after the last step
    uint relaxed; // vista_block_store: the eroded field is g_relax[src..]
    uint src;     // offset (floats) of the relaxed level 0 in g_relax
    uint eroded;  // 0: no erosion ran (store the base as it is)
};

ConstantBuffer<BlockParams> g_block_params;
StructuredBuffer<uint>      g_perm;     // 512: permutation, twice
StructuredBuffer<float4>    g_world;    // world map: height, uplift, drainage, ridge
RWStructuredBuffer<float>   g_height;   // the block's eroding terrain, m
RWStructuredBuffer<float>   g_water;    // water depth, m
RWStructuredBuffer<float>   g_sediment; // 2 x n
RWStructuredBuffer<float4>  g_flux;
RWStructuredBuffer<float4>  g_flow;
RWStructuredBuffer<float>   g_relax;    // talus relaxation pyramid
RWStructuredBuffer<float2>  g_block;    // result: eroded height, water

[[vk::push_constant]] Push pc;

struct BufferPermutation : IPermutation {
    uint at(uint index) { return g_perm[index]; }
};

struct BufferWorld : IWorldMap {
    int res;
    float4 texel(int x, int z) { return g_world[uint(z * res + x)]; }
    float height(int x, int z) { return texel(x, z).x; }
    float uplift(int x, int z) { return texel(x, z).y; }
    float drainage(int x, int z) { return texel(x, z).z; }
    float ridge(int x, int z) { return texel(x, z).w; }
};

int block_res() { return g_block_params.block.z; }
uint count() { return uint(block_res() * block_res()); }
bool inside(uint3 id) { return int(id.x) < block_res() && int(id.y) < block_res(); }

[shader("compute")]
[numthreads(8, 8, 1)]
void vista_block_init(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    BlockParams p = g_block_params;
    int2 g = p.block.xy + int2(int(id.x) - p.block.w, int(id.y) - p.block.w);
    BufferPermutation perm;
    BufferWorld world;
    world.res = p.shape.e.y;
    VistaTexelGpu t = vista_height(perm, world, p.shape, g);
    uint i = id.y * uint(block_res()) + id.x;
    g_height[i] = t.height;
    g_water[i] = 0.0;
    g_sediment[i] = 0.0;
    g_sediment[count() + i] = 0.0;
    g_flux[i] = float4(0.0, 0.0, 0.0, 0.0);
    g_flow[i] = float4(0.0, 0.0, 0.0, 0.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void vista_block_store(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    uint i = id.y * uint(block_res()) + id.x;
    float h = g_height[i];
    if (pc.eroded != 0) {
        h = pc.relaxed != 0 ? g_relax[pc.src + i] : h + g_sediment[pc.cur * count() + i];
    }
    g_block[i] = float2(h, pc.eroded != 0 ? g_water[i] : 0.0);
}
