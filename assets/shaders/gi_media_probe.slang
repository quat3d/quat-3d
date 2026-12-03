// gi_media_probe.slang — evaluates lib/gi_lookup.slang's media lookup
// (probe_ambient) at a list of world positions, so GpuGiMediaLookup can
// compare the shader with its CPU mirror (engine/renderer/probe_ambient.hpp)
// on a cache that is not uniform: toroidal slots, buried probes, distance
// moments that reject probes (#486 review). A test kernel, as
// det_float_probe.slang is.
//
// Input i: xyz a world position. Output i: probe_ambient there (rgb the
// mean radiance, a the coverage).

import probe_volume;
import gi_lookup;

struct ProbePush {
    uint count;
    uint pad0;
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] ProbePush pc;

ConstantBuffer<ProbeVolumeConstants> g_volume;
Texture2D                            g_ambient;
Texture2D                            g_visibility;
Texture2D                            g_probe_data;
SamplerState                         g_linear; // bilinear, clamp to edge
StructuredBuffer<float4>             g_in;
RWStructuredBuffer<float4>           g_out;

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.count) return;
    ProbeMediaCache m;
    m.c = g_volume;
    m.ambient = g_ambient;
    m.visibility_atlas = g_visibility;
    m.probe_data = g_probe_data;
    m.linear_clamp = g_linear;
    g_out[id.x] = probe_ambient(m, g_in[id.x].xyz);
}
