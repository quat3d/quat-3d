// gi_lookup.slang — reading the R15 radiance cache (lib/probe_volume.slang)
// from any pass (R15.2): the deferred lighting pass, the forward
// transparents, the ocean surface and precipitation (surfaces, with a
// normal), and the froxel fog and particles (participating media, without
// one).
//
// Surfaces: gi_surface() is DDGI's volume sample (Majercik et al. 2019, sec.
// 4) blended over the caller's fallback ambient by the cache's coverage,
// plus the environment-map normalisation ratio for the specular (Lazarov
// 2013, "Getting More Physical in Call of Duty: Black Ops II", SIGGRAPH PBS
// course): the environment's prefiltered radiance is the whole, unoccluded
// sky, and inside a room it outshines the cache's correctly occluded diffuse
// light, so it is scaled by the cache's irradiance over the environment's
// own (luminance, at most 1).
//
// Media: a point in a medium has no normal; it scatters the light arriving
// from every direction (isotropically, or with a phase function the probes'
// low-order data cannot resolve). gi_media() reads each probe's mean
// incident radiance over the sphere, the L0 term of its radiance (the blend
// pass's blend_ambient), interpolated trilinearly between the eight lattice
// probes around the point. This is the probe-volume ambient of unified
// volumetric rendering (Hillaire 2015, "Physically Based and Unified
// Volumetric Rendering in Frostbite", SIGGRAPH Advances; Hooker 2016,
// "Volumetric Global Illumination at Treyarch", SIGGRAPH Advances). Each
// probe is weighted as the surfaces' lookup weights it, less what needs a
// normal (the wrap term, the normal and view bias): by DDGI's Chebyshev
// visibility of the relocated probe from the point, its distance moments
// read toward the point, then the weight crush, so a probe beyond a wall
// does not light the medium on this side; and by the share of its rays that
// did not start inside geometry. The ambient term and the probe states are
// read with Load(); the moments with the bilinear sampler, as the surfaces
// read them. CPU mirror: engine/renderer/probe_ambient.hpp.
//
// Both blend over the caller's fallback by coverage and fold in the cache's
// intensity (ProbeVolumeConstants.params.y); constants with blend.y = 0 (GI
// off: the passes bind zeroed constants) cover nothing.

import probe_volume;

public struct GiSample {
    public float3 irradiance; // E / pi around the normal (the fallback outside the cache)
    public float  specular;   // scale for the environment's prefiltered radiance
}

public GiSample gi_surface(ProbeVolumeCache cache, float3 position, float3 normal,
                           float3 view_dir, float3 fallback) {
    if (cache.c.blend.y < 0.5) return gi_off(fallback);
    return gi_shade(cache, cache.irradiance(position, normal, view_dir), fallback);
}

// gi_surface for a surface the voxel scene does not hold (the forward
// passes' blended and transparent surfaces, #572): probes classification
// switched off for lacking a surface nearby light it with their mean
// radiance from `ambient` (the cache's ambient atlas) instead of being
// skipped, so a pane in open air does not read black.
public GiSample gi_surface_open(ProbeVolumeCache cache, Texture2D ambient, float3 position,
                                float3 normal, float3 view_dir, float3 fallback) {
    if (cache.c.blend.y < 0.5) return gi_off(fallback);
    return gi_shade(cache, cache.irradiance_open(ambient, position, normal, view_dir), fallback);
}

GiSample gi_off(float3 fallback) {
    GiSample s;
    s.irradiance = fallback;
    s.specular = 1.0;
    return s;
}

GiSample gi_shade(ProbeVolumeCache cache, float4 gi, float3 fallback) {
    GiSample s;
    s.irradiance = lerp(fallback, gi.rgb * cache.c.params.y, gi.a);
    // The ratio ignores the cache's intensity, an artistic gain on the
    // diffuse term alone; bounce light brighter than the sky does not
    // brighten the sky's reflection.
    const float3 lum_w = float3(0.2126, 0.7152, 0.0722);
    float sky = dot(fallback, lum_w);
    float ratio = sky > 1e-6 ? saturate(dot(gi.rgb, lum_w) / sky) : 1.0;
    s.specular = lerp(1.0, ratio, gi.a);
    return s;
}

// What media read the cache through: its constants, the probes' ambient
// term, distance moments and states, and a bilinear clamp sampler.
public struct ProbeMediaCache {
    public ProbeVolumeConstants c;
    public Texture2D            ambient;          // rgb mean radiance, a open share
    public Texture2D            visibility_atlas; // rg mean, mean^2 distance
    public Texture2D            probe_data;       // xyz offset (spacings), a state
    public SamplerState         linear_clamp;
}

// One level's mean radiance at `position` (rgb) and the sum of the weights
// that produced it (a; 0 where every probe around started inside geometry).
// Mirrors probe_ambient_level in probe_ambient.hpp.
public float4 probe_ambient_level(ProbeMediaCache m, int level, float3 position) {
    ProbeVolumeConstants c = m.c;
    ProbeLevel lv = c.levels[level];
    float3 lo = probe_lattice_position(c, level, int3(0, 0, 0));
    float3 rel = (position - lo) / lv.spacing.x;
    int3 base = clamp(int3(floor(rel)), int3(0, 0, 0), c.counts.xyz - 1);
    float3 alpha = saturate(rel - float3(base));
    float2 vis_size;
    m.visibility_atlas.GetDimensions(vis_size.x, vis_size.y);
    float3 sum = float3(0.0, 0.0, 0.0);
    float weights = 0.0;
    for (int i = 0; i < 8; ++i) {
        int3 offset = int3(i, i >> 1, i >> 2) & 1;
        int3 local = clamp(base + offset, int3(0, 0, 0), c.counts.xyz - 1);
        ProbeRef p;
        p.level = level;
        p.slot = probe_slot_of_local(c, level, local);
        int2 tile = probe_tile(c, p);
        float4 v = m.ambient.Load(int3(tile, 0));
        float4 data = m.probe_data.Load(int3(tile, 0));
        // Inactive probes count: their moments follow their fixed rays
        // (gi_probe_blend.slang), and open air is what switches them off.
        float3 to_point = position - probe_position(c, level, local, data);
        float dist = length(to_point);
        float3 dir = dist > 1e-4 ? to_point / dist : float3(0.0, 1.0, 0.0);
        float2 vis_uv = probe_atlas_uv(c, p, dir, c.atlas.y, vis_size);
        float2 moments = m.visibility_atlas.SampleLevel(m.linear_clamp, vis_uv, 0.0).rg;
        float w = probe_crush(max(1e-6, max(0.05, probe_chebyshev(c, level, dist, moments))));
        float3 t = max(0.001, lerp(1.0 - alpha, alpha, float3(offset)));
        w *= t.x * t.y * t.z * v.a;
        sum += w * v.rgb;
        weights += w;
    }
    return float4(weights > 1e-6 ? sum / weights : float3(0.0, 0.0, 0.0), weights);
}

// The cache's mean incident radiance at `position` (rgb, not premultiplied)
// and its coverage there (a), the finest covering level blended into the
// next across its fade band, as ProbeVolumeCache.irradiance() does.
public float4 probe_ambient(ProbeMediaCache m, float3 position) {
    ProbeVolumeConstants c = m.c;
    float3 sum = float3(0.0, 0.0, 0.0);
    float remaining = 1.0;
    for (int l = 0; l < c.info.x && remaining > 1e-3; ++l) {
        float coverage = probe_level_coverage(c, l, position);
        if (coverage <= 0.0) continue;
        sum += remaining * coverage * probe_ambient_level(m, l, position).rgb;
        remaining *= 1.0 - coverage;
    }
    float covered = 1.0 - remaining;
    return float4(covered > 1e-4 ? sum / covered : float3(0.0, 0.0, 0.0), covered);
}

// The isotropic ambient radiance a medium at `position` scatters: the
// cache's (times its intensity) blended over `fallback` (the sky's) by the
// cache's coverage.
public float3 gi_media(ProbeMediaCache m, float3 position, float3 fallback) {
    if (m.c.blend.y < 0.5) return fallback;
    float4 gi = probe_ambient(m, position);
    return lerp(fallback, gi.rgb * m.c.params.y, gi.a);
}
