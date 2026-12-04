// gi_probe_blend.slang — folds this frame's ray results into the R15
// radiance cache's octahedral atlases (Majercik et al., "Dynamic Diffuse
// Global Illumination with Ray-Traced Irradiance Fields", JCGT 2019, sec.
// 4.2), whichever tier traced them.
//
// One workgroup per probe tile (interior texels plus the one-texel border).
// Each interior texel averages the rays around its direction — the
// irradiance with cosine weights (the stored value is E / pi), the distance
// moments (mean, mean^2) with cosine^50 weights, distances clamped to one
// probe cell diagonal — then blends with its previous value by the hysteresis.
// A probe that just scrolled in (or a restart) takes the new value outright;
// a large change lowers the hysteresis so lights switching on show quickly
// (Majercik et al. 2021, sec. 4). Border texels then copy the interior texel
// across the octahedron's fold (oct_border_source in probe_grid.hpp), so
// bilinear taps at a tile's edge read the directions beyond it.
//
// blend_ambient (R15.2) keeps each probe's mean incident radiance over the
// whole sphere, the L0 term participating media read (lib/gi_lookup.slang):
// the plain mean of every ray traced this frame that did not hit a back
// face (the rays are spherical Fibonacci sets, equal solid angle each), and
// in alpha the share of traced rays that did not. Inactive probes trace
// their fixed rays only, so probes in open air, which classification
// switches off for surfaces, still follow the light media need. One thread
// per probe sums its rays in ray order, so the result is reproducible and
// matches the CPU reference (probe_ambient.hpp) to rounding.

import probe_volume;

ConstantBuffer<ProbeVolumeConstants>    g_volume;
Texture2D                               g_rays;       // rgb radiance, a hit distance
Texture2D                               g_probe_data; // this frame's states (relocate pass)
[format("rgba16f")] RWTexture2D<float4> g_irradiance; // rgb E / pi
[format("rg16f")] RWTexture2D<float2>   g_visibility; // mean, mean^2 distance
[format("rgba16f")] RWTexture2D<float4> g_ambient;    // rgb mean radiance, a open share

static const float DISTANCE_SHARPNESS = 50.0;
// A texel whose new value differs from its history by more than this
// fraction blends with less history.
static const float CHANGE_THRESHOLD = 0.25;

// The hysteresis of a value moving from `previous` to `result` (Majercik et
// al. 2021, sec. 4: a large change keeps less history).
float blend_hysteresis(ProbeVolumeConstants c, float3 previous, float3 result) {
    float h = c.blend.x;
    float3 delta = abs(result - previous);
    float scale = max(max(previous.r, max(previous.g, previous.b)), 0.05);
    if (max(delta.r, max(delta.g, delta.b)) > CHANGE_THRESHOLD * scale) h = max(0.0, h - 0.15);
    return h;
}

groupshared float4 gs_tile[16 * 16];

// The interior texel `t` (1..n) value of probe `p` for direction
// `dir`: irradiance (rgb) or distance moments (rg), from the rays from
// `first_ray` on (PROBE_FIXED_RAYS: the rotated set; 0: the fixed set too).
float4 integrate<let DISTANCE : int>(ProbeVolumeConstants c, ProbeRef p, float3 dir,
                                     uint first_ray, out float weight) {
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    weight = 0.0;
    // The farthest a lookup asks of this probe: its points lie in the cell
    // of eight probes around them, so one is at most the cell's diagonal away
    // (a relocated probe, up to 0.45 spacing off per axis, can be farther only
    // from the corner opposite it, where its trilinear weight is at most
    // 0.45^3, about 9 %). A hit beyond that answers no query; it only drags
    // the mean past a nearer occluder. Clamped at 1.5 diagonals before #504:
    // a probe 1.1 m above a 0.4 m roof read a mean hit of 2.16 m toward a
    // point 2.33 m away where the roof is 1.28 m along that direction: the
    // lobe's grazing hits ran out to the old 5.2 m clamp.
    float max_distance = c.levels[p.level].spacing.x * 1.7320508;
    uint columns = probe_ray_columns(c);
    uint index = probe_linear(c, p);
    for (uint ray = first_ray; ray < columns; ++ray) {
        float4 r = g_rays.Load(int3(probe_ray_texel(c, index, ray), 0));
        if (r.a <= 0.5 * PROBE_UNTRACED) continue; // skipped while inactive
        float cosine = dot(dir, probe_ray_direction(c, ray));
        if (DISTANCE != 0) {
            float w = pow(saturate(cosine), DISTANCE_SHARPNESS);
            float d = min(abs(r.a), max_distance);
            sum.xy += w * float2(d, d * d);
            weight += w;
        } else {
            if (r.a < 0.0) continue; // back faces bring no light
            float w = saturate(cosine);
            sum.rgb += w * r.rgb;
            weight += w;
        }
    }
    return weight > 1e-5 ? sum / weight : sum;
}

// DISTANCE: 0 blends the irradiance atlas, 1 the distance moments (a
// compile-time choice, so each entry point touches only its own atlas).
void blend_tile<let DISTANCE : int>(uint3 group, uint3 thread, int n) {
    ProbeVolumeConstants c = g_volume;
    ProbeRef probe;
    probe.level = int(group.y) / c.counts.z;
    probe.slot = int3(int(group.x) % c.counts.x, int(group.x) / c.counts.x,
                      int(group.y) % c.counts.z);
    if (probe.slot.y >= c.counts.y || probe.level >= c.info.x) return;
    int3 local = probe_local_of_slot(c, probe);
    int2 origin = probe_tile(c, probe) * (n + 2);
    int2 t = int2(thread.xy);
    bool active = g_probe_data.Load(int3(probe_tile(c, probe), 0)).a < 0.5;
    bool restart = probe_restarts(c, probe.level, local);
    // Not traced this frame: the tile keeps its texels (uniform over the
    // workgroup, so the early return precedes every barrier).
    if (!probe_updates(c, probe.level, local, restart)) return;
    bool interior = all(t >= 1) && all(t <= n);
    if (interior) {
        int2 texel = origin + t;
        float4 previous;
        if (DISTANCE != 0) {
            previous = float4(g_visibility[texel], 0.0, 0.0);
        } else {
            previous = g_irradiance[texel];
        }
        float4 value = previous;
        // An inactive probe traces its fixed rays only; surfaces skip it,
        // but media read its distance moments (lib/gi_lookup.slang), so its
        // visibility follows those rays (32 directions: the cos^50 lobes of
        // the moments still overlap between them).
        bool fixed_only = DISTANCE != 0 && !active && !restart;
        if (active || restart || fixed_only) {
            float2 uv = (float2(t - 1) + 0.5) / float(n) * 2.0 - 1.0;
            float weight;
            uint first = fixed_only ? 0u : uint(PROBE_FIXED_RAYS);
            float4 result = integrate<DISTANCE>(c, probe, probe_oct_decode(uv), first, weight);
            if (weight <= 1e-5 && !restart) result = previous;
            float h = restart ? 0.0 : c.blend.x;
            if (DISTANCE == 0 && !restart) h = blend_hysteresis(c, previous.rgb, result.rgb);
            value = restart ? result : lerp(result, previous, h);
        }
        gs_tile[t.y * 16 + t.x] = value;
    }
    GroupMemoryBarrierWithGroupSync();
    if (any(t > n + 1)) return;
    // Interior texels write themselves, border texels their fold's source.
    int2 src = t;
    if (!interior) {
        float2 uv = (float2(t - 1) + 0.5) / float(n) * 2.0 - 1.0;
        for (int k = 0; k < 2; ++k) {
            if (uv.x < -1.0) uv = float2(-2.0 - uv.x, -uv.y);
            if (uv.x > 1.0) uv = float2(2.0 - uv.x, -uv.y);
            if (uv.y < -1.0) uv = float2(-uv.x, -2.0 - uv.y);
            if (uv.y > 1.0) uv = float2(-uv.x, 2.0 - uv.y);
        }
        src = clamp(int2(floor((uv + 1.0) * 0.5 * float(n))), int2(0, 0), int2(n - 1, n - 1)) + 1;
    }
    float4 v = gs_tile[src.y * 16 + src.x];
    int2 texel = origin + t;
    if (DISTANCE != 0) {
        g_visibility[texel] = v.xy;
    } else {
        g_irradiance[texel] = float4(v.rgb, 1.0);
    }
}

[shader("compute")]
[numthreads(8, 8, 1)]
void blend_irradiance(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID) {
    blend_tile<0>(group, thread, g_volume.atlas.x);
}

[shader("compute")]
[numthreads(16, 16, 1)]
void blend_visibility(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID) {
    blend_tile<1>(group, thread, g_volume.atlas.y);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void blend_ambient(uint3 tid : SV_DispatchThreadID) {
    ProbeVolumeConstants c = g_volume;
    uint index = tid.x;
    if (index >= probe_total(c)) return;
    ProbeRef probe = probe_of_linear(c, index);
    int3 local = probe_local_of_slot(c, probe);
    bool restart = probe_restarts(c, probe.level, local);
    if (!probe_updates(c, probe.level, local, restart)) return;
    float3 sum = float3(0.0, 0.0, 0.0);
    uint traced = 0;
    uint open = 0;
    uint columns = probe_ray_columns(c);
    for (uint ray = 0; ray < columns; ++ray) {
        float4 r = g_rays.Load(int3(probe_ray_texel(c, index, ray), 0));
        if (r.a <= 0.5 * PROBE_UNTRACED) continue; // skipped while inactive
        ++traced;
        if (r.a < 0.0) continue; // a back face: the ray started inside geometry
        ++open;
        sum += r.rgb;
    }
    int2 texel = probe_tile(c, probe);
    float4 previous = restart ? float4(0.0, 0.0, 0.0, 0.0) : g_ambient[texel];
    if (traced == 0) {
        g_ambient[texel] = previous;
        return;
    }
    float4 result = float4(open > 0 ? sum / float(open) : float3(0.0, 0.0, 0.0),
                           float(open) / float(traced));
    float h = restart ? 0.0 : blend_hysteresis(c, previous.rgb, result.rgb);
    g_ambient[texel] = lerp(result, previous, h);
}
