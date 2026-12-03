// vista_probe.slang — evaluates one stage of the vista refinement
// (lib/terrain_vista_common.slang) on a list of synthetic inputs, so
// GpuVistaProbe can compare it with src/terrain/vista_synth.cpp bit for bit
// on its own (#448). Loaded with ShaderLoadOptions::strict_float, like the
// vista kernels.
//
// Mode 0, vista_detail: input 2i = (world height, world grad x, grad z,
// uplift), 2i + 1 = (ridge, drainage, gf x, gf z).
// Mode 1, vista_gullies: input 2i = (local x, local z, height, -),
// 2i + 1 = (grad x, grad z, -, -).
// Output i: (height, grad x, grad z, drainage).
// Mode 2, gully_point: input 2i = (cell x, cell z, octave, wavelength m).
// Output i: (point x, point z, -, -).

import terrain_noise;
import terrain_vista_common;

struct ProbePush {
    uint count;
    uint mode; // 0 detail, 1 gullies, 2 gully_point
    uint pad0;
    uint pad1;
}
[[vk::push_constant]] ProbePush pc;

StructuredBuffer<VistaShapeGpu> g_shape; // one element
StructuredBuffer<uint>          g_perm;  // 512: permutation, twice
StructuredBuffer<float4>        g_in;
RWStructuredBuffer<float4>      g_out;

struct BufferPermutation : IPermutation {
    uint at(uint index) { return g_perm[index]; }
};

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.count) return;
    VistaShapeGpu k = g_shape[0];
    float4 a = g_in[2 * id.x];
    float4 b = g_in[2 * id.x + 1];
    if (pc.mode == 0u) {
        WorldSampleGpu w;
        w.height = a.x;
        w.grad = a.yz;
        w.uplift = a.w;
        w.ridge = b.x;
        w.drainage = b.y;
        BufferPermutation perm;
        VistaTexelGpu t = vista_detail(perm, k, w, b.zw);
        g_out[id.x] = float4(t.height, t.grad, t.drainage);
    } else if (pc.mode == 2u) {
        g_out[id.x] = float4(gully_point(a.xy, uint(a.z), a.w), 0.0, 0.0);
    } else {
        float height = a.z;
        float2 grad = b.xy;
        vista_gullies(k, a.xy, height, grad);
        g_out[id.x] = float4(height, grad, 0.0);
    }
}
