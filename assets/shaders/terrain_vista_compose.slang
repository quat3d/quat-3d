// terrain_vista_compose.slang — a vista tile from its 4 erosion blocks on the
// GPU (ROADMAP R26.1).
//
// vista_compose, one thread per tile texel: the partition-of-unity blend of
// the eroded blocks centred on the tile's corners (terrain::vista_block_weight;
// order (0,0), (1,0), (0,1), (1,1), a block read only where its weight is
// non-zero), the field maps from the blended water and the pre-erosion field
// (terrain_vista_common.slang vista_height), packed RGBA16 UNORM
// (terrain/terrain_fields.hpp). CPU reference: src/terrain/vista_generate.cpp.

import terrain_noise;
import terrain_vista_common;

// Mirrors TerrainVistaSynth's ComposeUniforms (std140).
struct ComposeParams {
    VistaShapeGpu shape;
    int4          tile;   // world tile x, z; tile resolution; block resolution
    int4          layout; // overlap, half, blend start (middle - overlap), -
    float4        scale;  // 1 / (2 overlap), 1 / cell², -, -
    float4        fields; // 1 / deposition scale, 1 / wear scale, 1 / curvature scale, -
};

ConstantBuffer<ComposeParams> g_compose;
StructuredBuffer<uint>        g_perm;
StructuredBuffer<float4>      g_world;
StructuredBuffer<float2>      g_block0; // corner (0, 0)
StructuredBuffer<float2>      g_block1; // corner (1, 0)
StructuredBuffer<float2>      g_block2; // corner (0, 1)
StructuredBuffer<float2>      g_block3; // corner (1, 1)
RWStructuredBuffer<float>     g_tile_height;
RWStructuredBuffer<uint2>     g_tile_fields; // RGBA16 UNORM, little-endian pairs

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

// terrain::vista_block_weight.
float block_weight(int x) {
    float a = clamp(float(x - g_compose.layout.z) * g_compose.scale.x, 0.0, 1.0);
    return a * a * (3.0 - 2.0 * a);
}

float2 block_texel(uint b, int x, int z) {
    ComposeParams p = g_compose;
    int last = p.tile.z - 1;
    int cx = int(b & 1u);
    int cz = int(b >> 1u);
    uint i = uint((z - cz * last + p.layout.y) * p.tile.w + (x - cx * last + p.layout.y));
    if (b == 0) return g_block0[i];
    if (b == 1) return g_block1[i];
    if (b == 2) return g_block2[i];
    return g_block3[i];
}

// Blended (eroded height, water) at tile texel (x, z) (may be one texel outside).
float2 blend(int x, int z) {
    float sx = block_weight(x);
    float sz = block_weight(z);
    float4 w = float4((1.0 - sx) * (1.0 - sz), sx * (1.0 - sz), (1.0 - sx) * sz, sx * sz);
    float h = 0.0;
    float water = 0.0;
    for (uint b = 0; b < 4; ++b) {
        float wb = b == 0 ? w.x : (b == 1 ? w.y : (b == 2 ? w.z : w.w));
        if (wb == 0.0) continue;
        float2 t = block_texel(b, x, z);
        h += t.x * wb;
        water += t.y * wb;
    }
    return float2(h, water);
}

uint unorm16(float v) { return uint(clamp(v, 0.0, 1.0) * 65535.0 + 0.5); }

[shader("compute")]
[numthreads(8, 8, 1)]
void vista_compose(uint3 id : SV_DispatchThreadID) {
    ComposeParams p = g_compose;
    int res = p.tile.z;
    if (int(id.x) >= res || int(id.y) >= res) return;
    int x = int(id.x);
    int z = int(id.y);
    float2 c = blend(x, z);
    float h = c.x;

    BufferPermutation perm;
    BufferWorld world;
    world.res = p.shape.e.y;
    int2 g = p.tile.xy * (res - 1) + int2(x, z);
    VistaTexelGpu t = vista_height(perm, world, p.shape, g);
    float change = h - t.height;
    float lap = ((blend(x - 1, z).x + blend(x + 1, z).x) + (blend(x, z - 1).x + blend(x, z + 1).x) -
                 4.0 * h) * p.scale.y;
    float wet = clamp(log2(1.0 + c.y * 100.0) * 0.125, 0.0, 1.0);

    uint i = uint(z * res + x);
    g_tile_height[i] = h;
    uint flow = unorm16(max(t.drainage, wet));
    uint dep = unorm16(max(change, 0.0) * p.fields.x);
    uint wear = unorm16(max(-change, 0.0) * p.fields.y);
    uint curv = unorm16(0.5 + 0.5 * clamp(lap * p.fields.z, -1.0, 1.0));
    g_tile_fields[i] = uint2(flow | (dep << 16), wear | (curv << 16));
}
