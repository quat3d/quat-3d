// terrain_world.slang — the vista world pass on the GPU (ROADMAP R26.1).
//
// Stream-power erosion with uplift over multiple-flow-direction routing:
// src/terrain/world_map.cpp's flow_row / drainage_row / height_row, op for
// op, one dispatch each (8x8 groups over the world grid):
//
//   world_flow      reciprocal of each texel's total MFD weight -> g_inv
//   world_drainage  one drainage sweep: g_area[cur] -> g_area[cur ^ 1]
//   world_height    implicit height update: g_height[cur] -> g_height[cur ^ 1]
//
// The initial heights and uplift mask (noise) come from the CPU
// (terrain::world_initial_state); the result is read back, normalised and
// masked on the CPU (terrain::finish_world_map), so CPU tiles and GPU tiles
// sample the same world bits. Every dispatch writes only its own texel and
// reads state no texel of the same dispatch writes, so the result is
// deterministic; it agrees with the CPU reference within the tolerance the
// GpuTerrainVista tests state (sqrt and division are not correctly rounded
// on GPUs, and a routing tie can resolve differently).

import terrain_noise;

// Mirrors TerrainVistaSynth's WorldUniforms (std140).
struct WorldParams {
    int4   grid; // resolution, -, -, -
    float4 step; // erode_dt, diffusion, uplift_dt, fill
    float4 misc; // receiver jitter, -, -, -
};

struct Push {
    uint cur; // bit 1: half of g_height holding the current heights; bit 0: of g_area
};

ConstantBuffer<WorldParams> g_world_params;
StructuredBuffer<float>     g_uplift; // n: [0, 1] mask, < 0: base level
RWStructuredBuffer<float>   g_height; // 2n: ping-pong
RWStructuredBuffer<float>   g_area;   // 2n: ping-pong
RWStructuredBuffer<float>   g_inv;    // n: 1 / total MFD weight, 0: none

[[vk::push_constant]] Push pc;

static const int2 k_offsets[8] = {
    int2(-1, -1), int2(0, -1), int2(1, -1), int2(-1, 0),
    int2(1, 0),   int2(-1, 1), int2(0, 1),  int2(1, 1),
};

int res() { return g_world_params.grid.x; }
uint idx(int x, int z) { return uint(z * res() + x); }
uint count() { return uint(res() * res()); }
bool on_border(int x, int z) {
    int last = res() - 1;
    return x == 0 || z == 0 || x == last || z == last;
}
bool is_outlet(uint i, int x, int z) { return on_border(x, z) || g_uplift[i] < 0.0; }

// world_map.cpp flow_weight: slope^2 toward neighbour k, jittered.
float flow_weight(uint h_base, uint i, int x, int z, uint k) {
    int2 o = k_offsets[k];
    float inv_d = (o.x != 0 && o.y != 0) ? 0.70710678 : 1.0;
    float drop = g_height[h_base + i] - g_height[h_base + idx(x + o.x, z + o.y)];
    if (!(drop > 0.0)) return 0.0;
    uint seed = hash_u32(i ^ 0x9E3779B9u);
    float jitter = 1.0 + g_world_params.misc.x * hash_unit(hash_u32(seed + k));
    float slope = drop * (inv_d * jitter);
    return slope * slope;
}

bool inside(uint3 id) { return int(id.x) < res() && int(id.y) < res(); }

[shader("compute")]
[numthreads(8, 8, 1)]
void world_flow(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    int x = int(id.x);
    int z = int(id.y);
    uint i = idx(x, z);
    uint h = (pc.cur >> 1) * count();
    float total = 0.0;
    if (!is_outlet(i, x, z)) {
        for (uint k = 0; k < 8; ++k) total += flow_weight(h, i, x, z, k);
    }
    g_inv[i] = total > 0.0 ? 1.0 / total : 0.0;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void world_drainage(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    int x = int(id.x);
    int z = int(id.y);
    int n = res();
    uint h = (pc.cur >> 1) * count(); // bit 1: height half, bit 0: area half
    uint src = (pc.cur & 1u) * count();
    uint dst = ((pc.cur & 1u) ^ 1u) * count();
    float a = 1.0;
    for (uint k = 0; k < 8; ++k) {
        int2 o = k_offsets[k];
        int nx = x + o.x;
        int nz = z + o.y;
        if (nx < 0 || nz < 0 || nx >= n || nz >= n) continue;
        uint j = idx(nx, nz);
        if (g_inv[j] == 0.0) continue;
        float w = flow_weight(h, j, nx, nz, 7u - k);
        a += g_area[src + j] * (w * g_inv[j]);
    }
    g_area[dst + idx(x, z)] = a;
}

// pc.cur: bit 1 height half (read; the other is written), bit 0 area half.
[shader("compute")]
[numthreads(8, 8, 1)]
void world_height(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    int x = int(id.x);
    int z = int(id.y);
    uint i = idx(x, z);
    uint h = (pc.cur >> 1) * count();
    uint out = ((pc.cur >> 1) ^ 1u) * count();
    uint a = (pc.cur & 1u) * count();
    if (is_outlet(i, x, z)) {
        g_height[out + i] = 0.0;
        return;
    }
    float4 k = g_world_params.step;
    float hc = g_height[h + i];
    float hl = g_height[h + idx(x - 1, z)];
    float hr = g_height[h + idx(x + 1, z)];
    float ht = g_height[h + idx(x, z - 1)];
    float hb = g_height[h + idx(x, z + 1)];
    float lap = ((hl + hr) + (ht + hb)) - 4.0 * hc;
    float base = hc + k.z * g_uplift[i] + k.y * lap;
    float result = 0.0;
    if (g_inv[i] == 0.0) {
        float lowest = 3.402823e38;
        for (uint d = 0; d < 8; ++d) {
            int2 o = k_offsets[d];
            lowest = min(lowest, g_height[h + idx(x + o.x, z + o.y)]);
        }
        result = max(base, lowest + k.w);
    } else {
        float scale = k.x * sqrt(g_area[a + i]) * g_inv[i];
        float sum_c = 0.0;
        float sum_ch = 0.0;
        for (uint d = 0; d < 8; ++d) {
            int2 o = k_offsets[d];
            float inv_d = (o.x != 0 && o.y != 0) ? 0.70710678 : 1.0;
            float c = scale * flow_weight(h, i, x, z, d) * inv_d;
            sum_c += c;
            sum_ch += c * g_height[h + idx(x + o.x, z + o.y)];
        }
        result = (base + sum_ch) / (1.0 + sum_c);
    }
    g_height[out + i] = result;
}
