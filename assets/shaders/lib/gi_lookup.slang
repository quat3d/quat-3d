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
// probes around the point and weighted by the share of each probe's rays
// that did not start inside geometry. This is the probe-volume ambient of
// unified volumetric rendering (Hillaire 2015, "Physically Based and Unified
// Volumetric Rendering in Frostbite", SIGGRAPH Advances; Hooker 2016,
// "Volumetric Global Illumination at Treyarch", SIGGRAPH Advances): one
// lookup per froxel instead of eight octahedral fetches with visibility per
// level. The interpolation is done by hand from Load()s, so the result does
// not depend on a GPU's bilinear weight precision and has a CPU mirror
// (engine/renderer/probe_ambient.hpp).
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
    GiSample s;
    s.irradiance = fallback;
    s.specular = 1.0;
    if (cache.c.blend.y < 0.5) return s;
    float4 gi = cache.irradiance(position, normal, view_dir);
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

// One level's mean radiance at `position` (rgb) and the sum of the weights
// that produced it (a; 0 where every probe around started inside geometry).
// Mirrors probe_ambient_level in probe_ambient.hpp.
public float4 probe_ambient_level(ProbeVolumeConstants c, Texture2D ambient, int level,
                                  float3 position) {
    ProbeLevel lv = c.levels[level];
    float3 lo = probe_lattice_position(c, level, int3(0, 0, 0));
    float3 rel = (position - lo) / lv.spacing.x;
    int3 base = clamp(int3(floor(rel)), int3(0, 0, 0), c.counts.xyz - 1);
    float3 alpha = saturate(rel - float3(base));
    float3 sum = float3(0.0, 0.0, 0.0);
    float weights = 0.0;
    for (int i = 0; i < 8; ++i) {
        int3 offset = int3(i, i >> 1, i >> 2) & 1;
        int3 local = clamp(base + offset, int3(0, 0, 0), c.counts.xyz - 1);
        ProbeRef p;
        p.level = level;
        p.slot = probe_slot_of_local(c, level, local);
        float4 v = ambient.Load(int3(probe_tile(c, p), 0));
        float3 t = lerp(1.0 - alpha, alpha, float3(offset));
        float w = t.x * t.y * t.z * v.a;
        sum += w * v.rgb;
        weights += w;
    }
    return float4(weights > 1e-6 ? sum / weights : float3(0.0, 0.0, 0.0), weights);
}

// The cache's mean incident radiance at `position` (rgb, not premultiplied)
// and its coverage there (a), the finest covering level blended into the
// next across its fade band, as ProbeVolumeCache.irradiance() does.
public float4 probe_ambient(ProbeVolumeConstants c, Texture2D ambient, float3 position) {
    float3 sum = float3(0.0, 0.0, 0.0);
    float remaining = 1.0;
    for (int l = 0; l < c.info.x && remaining > 1e-3; ++l) {
        float coverage = probe_level_coverage(c, l, position);
        if (coverage <= 0.0) continue;
        sum += remaining * coverage * probe_ambient_level(c, ambient, l, position).rgb;
        remaining *= 1.0 - coverage;
    }
    float covered = 1.0 - remaining;
    return float4(covered > 1e-4 ? sum / covered : float3(0.0, 0.0, 0.0), covered);
}

// The isotropic ambient radiance a medium at `position` scatters: the
// cache's (times its intensity) blended over `fallback` (the sky's) by the
// cache's coverage.
public float3 gi_media(ProbeVolumeConstants c, Texture2D ambient, float3 position,
                       float3 fallback) {
    if (c.blend.y < 0.5) return fallback;
    float4 gi = probe_ambient(c, ambient, position);
    return lerp(fallback, gi.rgb * c.params.y, gi.a);
}
