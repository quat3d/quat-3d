// gi_surface_probe.slang — evaluates lib/gi_lookup.slang's surface lookup
// (gi_surface, what the lighting pass and the forward passes read) at a list
// of world positions, so tests can dump the cache's indirect light along a
// line or column and compare it with a path-traced reference (#572). A test
// kernel, as gi_media_probe.slang is.
//
// Input 2 i: xyz a world position. Input 2 i + 1: xyz the surface normal, w
// unused; the view direction is the fixed push-constant one.
// Output i: gi_surface there (rgb irradiance over a zero fallback, a the
// cache's coverage). Debug 16 i + 2 k, 16 i + 2 k + 1 for the finest level's
// k-th probe of the cell (k = x + 2 y + 4 z of the corner): (weight before
// the trilinear factor, trilinear factor, wrap weight, Chebyshev visibility)
// and (probe luminance in the atlas along the normal, active, distance,
// mean hit distance).

import probe_volume;
import gi_lookup;

struct SurfacePush {
    uint   count;
    uint   pad0;
    uint   pad1;
    uint   pad2;
    float4 view; // xyz: the view direction (camera to surface)
    float4 open; // x > 0.5: switched-off probes light by their ambient (gi_surface_open)
}
[[vk::push_constant]] SurfacePush pc;

ConstantBuffer<ProbeVolumeConstants> g_volume;
Texture2D                            g_irradiance;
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
    ProbeVolumeCache cache;
    cache.c = g_volume;
    cache.irradiance_atlas = g_irradiance;
    cache.visibility_atlas = g_visibility;
    cache.probe_data = g_probe_data;
    cache.linear_clamp = g_linear;
    cache.history_only = false;
    float3 position = g_in[2 * id.x].xyz;
    float3 normal = g_in[2 * id.x + 1].xyz;
    float3 view = pc.view.xyz;
    GiSample s = pc.open.x > 0.5
        ? gi_surface_open(cache, g_ambient, position, normal, view, float3(0.0, 0.0, 0.0))
        : gi_surface(cache, position, normal, view, float3(0.0, 0.0, 0.0));
    float4 gi = pc.open.x > 0.5 ? cache.irradiance_open(g_ambient, position, normal, view)
                                : cache.irradiance(position, normal, view);
    g_out[id.x] = float4(s.irradiance, gi.a);

    // The finest level's per-probe terms, as level_irradiance reads them.
    ProbeVolumeConstants c = g_volume;
    ProbeLevel lv = c.levels[0];
    float3 lo = probe_lattice_position(c, 0, int3(0, 0, 0));
    float3 biased = position + normal * lv.spacing.y - view * lv.spacing.z;
    float3 rel = (biased - lo) / lv.spacing.x;
    int3 base = clamp(int3(floor(rel)), int3(0, 0, 0), c.counts.xyz - 1);
    float3 alpha = saturate(rel - float3(base));
    float2 irr_size;
    g_irradiance.GetDimensions(irr_size.x, irr_size.y);
    float2 vis_size;
    g_visibility.GetDimensions(vis_size.x, vis_size.y);
    for (int i = 0; i < 8; ++i) {
        int3 offset = int3(i, i >> 1, i >> 2) & 1;
        int3 local = clamp(base + offset, int3(0, 0, 0), c.counts.xyz - 1);
        ProbeRef p;
        p.level = 0;
        p.slot = probe_slot_of_local(c, 0, local);
        float4 data = g_probe_data.Load(int3(probe_tile(c, p), 0));
        float3 probe = probe_position(c, 0, local, data);
        float3 trilinear = max(0.001, lerp(1.0 - alpha, alpha, float3(offset)));
        float tri = trilinear.x * trilinear.y * trilinear.z;
        float3 to_probe = normalize(probe - position);
        float wrap = (dot(to_probe, normal) + 1.0) * 0.5;
        wrap = wrap * wrap + 0.2;
        float3 biased_to_probe = probe - biased;
        float dist = length(biased_to_probe);
        float3 dir = biased_to_probe / max(dist, 1e-4);
        float2 moments =
            g_visibility.SampleLevel(g_linear, probe_atlas_uv(c, p, -dir, c.atlas.y, vis_size), 0.0).rg;
        float cheb = max(0.05, probe_chebyshev(c, 0, dist, moments));
        float w = probe_crush(max(1e-6, wrap * cheb));
        float3 e = g_irradiance
                       .SampleLevel(g_linear, probe_atlas_uv(c, p, normal, c.atlas.x, irr_size), 0.0)
                       .rgb;
        g_debug[id.x * 16 + i * 2] = float4(w, tri, wrap, cheb);
        g_debug[id.x * 16 + i * 2 + 1] =
            float4(dot(e, float3(0.2126, 0.7152, 0.0722)), data.a < 0.5 ? 1.0 : 0.0, dist, moments.x);
    }
}
