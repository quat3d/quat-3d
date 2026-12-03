// gi_media_probe.slang — evaluates lib/gi_lookup.slang's media lookup
// (probe_ambient) at a list of world positions, so GpuGiMediaLookup can
// compare the shader with its CPU mirror (engine/renderer/probe_ambient.hpp)
// on a cache that is not uniform: toroidal slots, buried probes, distance
// moments that reject probes (#486 review). A test kernel, as
// det_float_probe.slang is.
//
// Input i: xyz a world position. Output i: probe_ambient there (rgb the
// mean radiance, a the coverage). Debug output 16 i + 2 k, 16 i + 2 k + 1:
// what the finest level's lookup read for its k-th probe (k = x + 2 y + 4 z
// of the cell corner): (weight before trilinear, distance, moments) and
// (relocation offset in spacings, open share) — printed by the test when
// the GPU and the CPU mirror part.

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
RWStructuredBuffer<float4>           g_debug;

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
    float3 position = g_in[id.x].xyz;
    g_out[id.x] = probe_ambient(m, position);

    // The finest level's per-probe inputs, as probe_ambient_level reads them.
    ProbeVolumeConstants c = g_volume;
    float3 lo = probe_lattice_position(c, 0, int3(0, 0, 0));
    float3 rel = (position - lo) / c.levels[0].spacing.x;
    int3 base = clamp(int3(floor(rel)), int3(0, 0, 0), c.counts.xyz - 1);
    float2 vis_size;
    g_visibility.GetDimensions(vis_size.x, vis_size.y);
    for (int i = 0; i < 8; ++i) {
        int3 offset = int3(i, i >> 1, i >> 2) & 1;
        int3 local = clamp(base + offset, int3(0, 0, 0), c.counts.xyz - 1);
        ProbeRef p;
        p.level = 0;
        p.slot = probe_slot_of_local(c, 0, local);
        int2 tile = probe_tile(c, p);
        float4 v = g_ambient.Load(int3(tile, 0));
        float4 data = g_probe_data.Load(int3(tile, 0));
        float3 to_point = position - probe_position(c, 0, local, data);
        float dist = length(to_point);
        float3 dir = dist > 1e-4 ? to_point / dist : float3(0.0, 1.0, 0.0);
        float2 moments =
            g_visibility.SampleLevel(g_linear, probe_atlas_uv(c, p, dir, c.atlas.y, vis_size), 0.0).rg;
        float w = probe_crush(max(1e-6, max(0.05, probe_chebyshev(c, 0, dist, moments))));
        g_debug[id.x * 16 + i * 2] = float4(w, dist, moments);
        g_debug[id.x * 16 + i * 2 + 1] = float4(data.xyz, v.a);
    }
}
