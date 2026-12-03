// det_float_probe.slang — evaluates lib/det_float.slang on a list of inputs,
// so GpuDetFloat can compare the GPU's results with src/terrain/det_float.cpp
// bit for bit (#425). Loaded with ShaderLoadOptions::strict_float, like the
// kernels that use det_float.
//
// Input i: (x in [0, 1], e in [1, 4], phase, positive w). Output 2i:
// (sin phase, cos phase, pow01(x, e), pow01(x, e - 1) from pow01_pair);
// output 2i + 1: (rcp w, rsqrt w, smoothstep(0.08, 0.6, x), pow01(x, e) from
// pow01_pair).

import det_float;

struct ProbePush {
    uint count;
    uint pad0;
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] ProbePush pc;

StructuredBuffer<float4>   g_in;
RWStructuredBuffer<float4> g_out;

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.count) return;
    float4 v = g_in[id.x];
    float s;
    float c;
    det_sincos(v.z, s, c);
    float p_e;
    float p_e1;
    det_pow01_pair(v.x, v.y, p_e, p_e1);
    g_out[2 * id.x] = float4(s, c, det_pow01(v.x, v.y), p_e1);
    g_out[2 * id.x + 1] = float4(det_rcp(v.w), det_rsqrt(v.w), det_smoothstep(0.08, 0.6, v.x), p_e);
}
