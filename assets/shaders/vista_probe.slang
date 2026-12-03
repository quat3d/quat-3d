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
// Output i: (point x, point z, jitter x, jitter z).
// Mode 3, gully_point's vector steps on the same input: output i =
// (c + 0.1, c + 0.1 + 0.8 jitter), each 2 lanes.
// Mode 4, gully_point's former float2 form alone, output i = (point x,
// point z, 0, 0): the kernel in which MoltenVK lost the point's z lane
// (off by about its cell index x the wavelength, #448), kept as the
// reproduction of what the scalar lanes in terrain_vista_common avoid.

import terrain_noise;
import terrain_vista_common;

struct ProbePush {
    uint count;
    uint mode; // 0 detail, 1 gullies, 2 gully_point, 3 its steps, 4 float2 form
    uint pad0;
    uint pad1;
}
[[vk::push_constant]] ProbePush pc;

StructuredBuffer<VistaShapeGpu> g_shape; // one element
StructuredBuffer<uint>          g_perm;  // 512: permutation, twice
StructuredBuffer<float4>        g_in;
RWStructuredBuffer<float4>      g_out;

// gully_point before #448's scalar lanes, operation for operation.
float2 gully_point_vector(float2 c, uint octave, float wavelength) {
    uint ci = uint(int(c.x));
    uint cj = uint(int(c.y));
    uint h0 = hash_u32(ci * 73856093u ^ cj * 19349663u ^ octave * 83492791u);
    float2 jitter = float2(hash_unit(h0), hash_unit(hash_u32(h0)));
    return (c + 0.1 + 0.8 * jitter) * wavelength;
}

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
    } else if (pc.mode == 4u) {
        g_out[id.x] = float4(gully_point_vector(a.xy, uint(a.z), a.w), 0.0, 0.0);
    } else if (pc.mode == 2u || pc.mode == 3u) {
        float2 c = a.xy;
        uint h0 = hash_u32(uint(int(c.x)) * 73856093u ^ uint(int(c.y)) * 19349663u ^
                           uint(a.z) * 83492791u);
        float2 jitter = float2(hash_unit(h0), hash_unit(hash_u32(h0)));
        if (pc.mode == 2u) {
            g_out[id.x] = float4(gully_point(c, uint(a.z), a.w), jitter);
        } else {
            float2 s = c + 0.1;
            g_out[id.x] = float4(s, s + 0.8 * jitter);
        }
    } else {
        float height = a.z;
        float2 grad = b.xy;
        vista_gullies(k, a.xy, height, grad);
        g_out[id.x] = float4(height, grad, 0.0);
    }
}
