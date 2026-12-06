// probe_volume.slang — the world-space radiance cache of R15 (tier 0, R15.1):
// a camera-centred volume of irradiance probes, stored as DDGI does, and the
// IRadianceCache interface the lighting pass reads indirect diffuse light
// through. Every tracer tier writes the same per-probe ray results and the
// same atlases (gi_probe_blend.slang), so tiers 1 / 2 (an SDF tracer, ray
// queries) slot in behind this interface without touching its readers.
//
// CPU reference: engine/renderer/probe_grid.hpp (mirrors every function
// here; tests/renderer/probe_grid_test.cpp).
//
// References:
//   * Majercik, Guertin, Nowrouzezahrai, McGuire, "Dynamic Diffuse Global
//     Illumination with Ray-Traced Irradiance Fields", JCGT 8(2), 2019:
//     octahedral irradiance and mean / mean-squared distance per probe,
//     Chebyshev visibility, wrap shading, the surface bias, the weight crush.
//   * Majercik, Marrs, Spjut, McGuire, "Scaling Probe-Based Real-Time
//     Dynamic Global Illumination for Production", JCGT 10(2), 2021: probe
//     relocation and classification, infinite scrolling volumes.
//
// Units: a probe stores the cosine-weighted mean incident radiance around a
// direction, E / pi (the convention of the IBL irradiance cube and of the
// flat ambient), so a Lambert surface reflects albedo * value.

import int_mod; // euclid_mod (probe slots)

// One cascade level (mirrors engine::renderer::GpuProbeLevel, 48 bytes).
public struct ProbeLevel {
    public int4   base;      // xyz lattice coordinate of probe (0,0,0)
    public int4   prev_base; // xyz last frame's base, w 1 = this level restarts
    public float4 spacing;   // x spacing m, y normal bias m, z view bias m, w edge fade m
}

public static const int PROBE_MAX_LEVELS = 3;

// Mirrors engine::renderer::GpuProbeVolume (std140, 272 bytes).
public struct ProbeVolumeConstants {
    public int4   counts;    // xyz probes per axis (every level), w probes per level
    public int4   info;      // x levels, y rays per probe, z frame, w 1 = every probe restarts
    public float4 params;    // x max ray distance m, y intensity, z relocation, w classification
    public float4 blend;     // x hysteresis, y enabled, z the tracer's hit-distance
                             // error in spacings
    public float4 rotation[3]; // this frame's ray rotation (columns)
    public int4   atlas;     // x irradiance interior, y visibility interior,
                             // z update period, w this frame's phase in it
    public ProbeLevel levels[PROBE_MAX_LEVELS];
}

// Rays traced in fixed (unrotated) directions ahead of the rotated ones:
// relocation and classification read them every frame (stable decisions),
// the irradiance / distance blends skip them (Majercik 2021, sec. 5).
public static const int PROBE_FIXED_RAYS = 32;
// Probe states in the probe-data texture's alpha.
public static const float PROBE_ACTIVE = 0.0;
public static const float PROBE_INACTIVE = 1.0;
// A probe without history (scrolled in, or every probe after a restart) is
// not updated all at once, which spent a whole frame's rays in one burst
// (#670): it waits for its own phase like any probe, UNSET, which lookups
// skip, and its first update (a restart: no history to blend with) marks it
// FRESH for that frame's blend passes. The next update rewrites a plain state.
public static const float PROBE_UNSET = 2.0;
public static const float PROBE_FRESH_ACTIVE = -1.0;
public static const float PROBE_FRESH_INACTIVE = 3.0;
public bool probe_is_unset(float4 data) { return abs(data.a - PROBE_UNSET) < 0.5; }
// Whether the state a blend pass reads (written by the relocate pass this
// frame) marks a probe whose history starts now.
public bool probe_is_fresh(float4 data) { return data.a < -0.5 || data.a > 2.5; }
// Backface hits are stored as -0.2 x their distance (Majercik 2021): short
// enough that the distance blend treats them as nearby walls.
public static const float PROBE_BACKFACE_SCALE = 0.2;
public static const float PROBE_MISS_DISTANCE = 1.0e27;
// A ray an inactive probe skipped (the blends ignore it).
public static const float PROBE_UNTRACED = -1.0e30;

static const float PV_PI = 3.14159265358979;

// A probe: its cascade level and storage slot (its local coordinate in the
// level follows from the slot and the level's base).
public struct ProbeRef {
    public int  level;
    public int3 slot;
}

// The probe local coordinate whose storage slot is `slot` this frame.
public int3 probe_local_of_slot(ProbeVolumeConstants c, ProbeRef p) {
    return euclid_mod(p.slot - c.levels[p.level].base.xyz, c.counts.xyz);
}

public int3 probe_slot_of_local(ProbeVolumeConstants c, int level, int3 local) {
    // base + local is negative below the world origin (lib/int_mod.slang).
    return euclid_mod(c.levels[level].base.xyz + local, c.counts.xyz);
}

// Index of a probe over every level (probe_linear_index on the CPU).
public uint probe_linear(ProbeVolumeConstants c, ProbeRef p) {
    return uint(p.slot.x + c.counts.x * (p.slot.y + c.counts.y * p.slot.z) + p.level * c.counts.w);
}

public ProbeRef probe_of_linear(ProbeVolumeConstants c, uint index) {
    int i = int(index);
    ProbeRef p;
    p.level = i / c.counts.w;
    i -= p.level * c.counts.w;
    p.slot = int3(i % c.counts.x, (i / c.counts.x) % c.counts.y, i / (c.counts.x * c.counts.y));
    return p;
}

// Probes every level holds in all.
public uint probe_total(ProbeVolumeConstants c) {
    return uint(c.counts.w * c.info.x);
}

// Probes per row of the ray-results image (keeps it inside the image size
// limit: 3 levels x 16384 probes fold into 3072 rows).
public static const uint PROBE_RAY_PROBES_PER_ROW = 16;

// Texel of ray `ray` of probe `index` in the ray-results image.
public int2 probe_ray_texel(ProbeVolumeConstants c, uint index, uint ray) {
    uint columns = uint(PROBE_FIXED_RAYS + c.info.y);
    return int2(int(ray + columns * (index % PROBE_RAY_PROBES_PER_ROW)),
                int(index / PROBE_RAY_PROBES_PER_ROW));
}

// Atlas tile of a probe (probe_tile on the CPU); also its probe-data texel.
public int2 probe_tile(ProbeVolumeConstants c, ProbeRef p) {
    return int2(p.slot.x + c.counts.x * p.slot.y, p.slot.z + p.level * c.counts.z);
}

public float3 probe_lattice_position(ProbeVolumeConstants c, int level, int3 local) {
    return float3(c.levels[level].base.xyz + local) * c.levels[level].spacing.x;
}

// True when probe `local` of `level` entered the volume this frame (or its
// level restarts): its slot holds another probe's history.
public bool probe_restarts(ProbeVolumeConstants c, int level, int3 local) {
    if (c.info.w != 0 || c.levels[level].prev_base.w != 0) return true;
    int3 a = c.levels[level].base.xyz + local;
    int3 pb = c.levels[level].prev_base.xyz;
    return any(a < pb) || any(a >= pb + c.counts.xyz);
}

// Amortised updates (probe_updates in probe_grid.hpp): the probe at
// `local` of `level` is traced, relocated and blended this frame when its
// lattice phase (x + 11 y + 13 z) mod period equals this frame's: face
// neighbours never share a frame, and a probe keeps its phase as the volume
// scrolls. A probe without history waits for its phase too (PROBE_UNSET), so
// no frame traces more than 1 / period of the probes, restarts included.
public bool probe_updates(ProbeVolumeConstants c, int level, int3 local) {
    int period = max(c.atlas.z, 1);
    if (period == 1) return true;
    int3 a = euclid_mod(c.levels[level].base.xyz + local, int3(period, period, period));
    int phase = (a.x + 11 * a.y + 13 * a.z) % period;
    return phase == c.atlas.w;
}

float pv_sign(float v) {
    return v >= 0.0 ? 1.0 : -1.0;
}

// Octahedral encoding onto [-1, 1]^2 (oct_encode / oct_decode on the CPU;
// named apart from the GBuffer's octahedral module, whose fold differs).
public float2 probe_oct_encode(float3 d) {
    float l1 = abs(d.x) + abs(d.y) + abs(d.z);
    float2 uv = d.xy / l1;
    if (d.z < 0.0) {
        uv = (1.0 - abs(uv.yx)) * float2(pv_sign(uv.x), pv_sign(uv.y));
    }
    return uv;
}

public float3 probe_oct_decode(float2 uv) {
    float3 d = float3(uv, 1.0 - abs(uv.x) - abs(uv.y));
    if (d.z < 0.0) {
        d.xy = (1.0 - abs(uv.yx)) * float2(pv_sign(uv.x), pv_sign(uv.y));
    }
    return normalize(d);
}

// Spherical Fibonacci point `i` of `n` (spherical_fibonacci on the CPU).
public float3 probe_fibonacci(uint i, uint n) {
    const float golden = (sqrt(5.0) * 0.5 + 0.5) - 1.0;
    float fi = float(i);
    float phi = 2.0 * PV_PI * frac(fi * golden);
    float cos_theta = 1.0 - (2.0 * fi + 1.0) / float(n);
    float sin_theta = sqrt(saturate(1.0 - cos_theta * cos_theta));
    return float3(cos(phi) * sin_theta, sin(phi) * sin_theta, cos_theta);
}

// Direction of ray column `ray`: the fixed set first, then this frame's
// rotated set.
public float3 probe_ray_direction(ProbeVolumeConstants c, uint ray) {
    if (ray < uint(PROBE_FIXED_RAYS)) {
        return probe_fibonacci(ray, uint(PROBE_FIXED_RAYS));
    }
    float3 d = probe_fibonacci(ray - uint(PROBE_FIXED_RAYS), uint(c.info.y));
    return normalize(c.rotation[0].xyz * d.x + c.rotation[1].xyz * d.y + c.rotation[2].xyz * d.z);
}

public uint probe_ray_columns(ProbeVolumeConstants c) {
    return uint(PROBE_FIXED_RAYS + c.info.y);
}

// Normalised atlas coordinates of direction `dir` in the tile of probe `p`
// (interior `n` texels plus a one-texel border), for a bilinear sample.
public float2 probe_atlas_uv(ProbeVolumeConstants c, ProbeRef p, float3 dir, int n,
                             float2 atlas_size) {
    float2 oct = probe_oct_encode(dir);
    float2 tile = float2(probe_tile(c, p) * (n + 2));
    float2 texel = tile + 1.0 + (oct * 0.5 + 0.5) * float(n);
    return texel / atlas_size;
}

// World position of probe `local` of `level` with its relocation offset
// (probe data xyz, in that level's spacings).
public float3 probe_position(ProbeVolumeConstants c, int level, int3 local, float4 data) {
    return probe_lattice_position(c, level, local) + data.xyz * c.levels[level].spacing.x;
}

// How much cascade `level` covers `position`: 1 inside, fading to 0 over
// the outer `spacing.w` metres of its probe lattice.
public float probe_level_coverage(ProbeVolumeConstants c, int level, float3 position) {
    if (c.blend.y < 0.5 || level >= c.info.x) return 0.0;
    float3 lo = probe_lattice_position(c, level, int3(0, 0, 0));
    float3 hi = probe_lattice_position(c, level, c.counts.xyz - 1);
    float3 inside = min(position - lo, hi - position);
    return saturate(min(inside.x, min(inside.y, inside.z)) /
                    max(c.levels[level].spacing.w, 1e-3));
}

// How much of the cascade covers `position` (the coarsest level reaches
// furthest).
public float probe_volume_coverage(ProbeVolumeConstants c, float3 position) {
    float covered = 0.0;
    for (int l = 0; l < c.info.x; ++l) covered = max(covered, probe_level_coverage(c, l, position));
    return covered;
}

// The two constants of the visibility term's Chebyshev bound (#504, tuned:
// the comments in probe_chebyshev give the numbers). Mirrored by
// probe_chebyshev in src/renderer/probe_ambient.cpp.
static const float probe_visibility_spread_of_mean = 0.3;
static const float probe_visibility_bleed_amount = 0.5;

// DDGI's visibility of a probe from a point `dist` m away, given the
// probe's distance moments (mean, mean^2) toward that point: Chebyshev's
// bound on the share of the probe's view in that direction that reaches
// past `dist`, cubed (Majercik et al. 2019, sec. 4.1); 1 when the point is
// nearer than the mean hit.
public float probe_chebyshev(ProbeVolumeConstants c, int level, float dist, float2 moments) {
    if (dist <= moments.x) return 1.0;
    // The moments carry the tracer's hit-distance error: a variance below it
    // would make the test reject probes by that error alone. At a wall's
    // base the biased point sits a few centimetres above the floor, its
    // distance to the probes equals their (quantised) floor hits within the
    // error, and with no variance left every near probe failed: a far
    // probe's tiny trilinear weight then decided the colour in voxel-sized
    // blocks (gi-room, PR #285). The floor is variance shadow maps' minimum
    // variance (Donnelly & Lauritzen 2006, sec. 3.1).
    float error = c.blend.z * c.levels[level].spacing.x;
    // Chebyshev's bound grows with the variance. A lobe laid over a plane
    // seen at a grazing angle is broad (the hit distance goes as 1 / cos of
    // the angle) and its far tail pulls the mean past the occluder, so the
    // spread is capped at 0.3 of the mean, never below the tracer's error.
    // 0.3 is tuned, not derived. In a model of a lobe over one plane (45 to
    // 75 degrees, 8 to 16 degrees of blur: tests/renderer/
    // probe_ambient_test.cpp) sigma / mean runs 0.16 to 0.53; with this cap
    // and the remap below, a point ON the plane keeps weight 0.9 or more
    // (except 0.56 at 75 degrees with 16 of blur) and one a metre behind it falls under
    // 0.01. The #504 roof probe (mean 1.98, sigma 1.08, 0.35 m short of the
    // point) weighed 0.74 uncapped, 0.48 / 0.31 / 0.12 / 0.002 capped at
    // 0.5 / 0.4 / 0.3 / 0.2 of the mean, all with the remap at 0.5.
    // A sweep of the CPU mirror over cap 0.3 / 0.4 / 0.5 and remap 0.4 / 0.5 /
    // 0.6 is in the #597 body: no corner of it is a cliff for the grazing
    // case (75 degrees, 16 of blur: 0.48 to 0.81), while the roof probe's
    // weight runs 0.05 to 0.55. The roof's share of the sky scales with that
    // weight (0.117 gave an estimated 0.8 % against the test's 2 %): caps of
    // 0.4 and 0.5 leave 0.31 and 0.48, an estimated 2 to 3 %, so 0.3 is the
    // largest of the three with a margin.
    float spread = max(probe_visibility_spread_of_mean * moments.x, error);
    float variance = clamp(abs(moments.x * moments.x - moments.y), error * error, spread * spread);
    float d = dist - moments.x;
    float chebyshev = variance / (variance + d * d);
    // Light-bleeding reduction (Lauritzen, "Summed-Area Variance Shadow Maps",
    // GPU Gems 3 ch. 8, sec. 8.4.3): Chebyshev's bound is an upper bound, high
    // even where the surface is nearly certain to occlude; remap the share
    // below `amount` to zero and the rest to 0..1. 0.5 is where the point
    // stands one standard deviation past the mean (the bound is 0.5 there);
    // Lauritzen suggests 0.2 to 0.6. The #504 roof probe's weight at amounts
    // 0 / 0.3 / 0.5 / 0.7 (spread cap 0.3): 0.41 / 0.26 / 0.12 / 0.003.
    chebyshev = saturate((chebyshev - probe_visibility_bleed_amount) / (1.0 - probe_visibility_bleed_amount));
    return max(chebyshev * chebyshev * chebyshev, 0.0);
}

// DDGI's crush of small probe weights: leaks through thin walls, where a
// probe's visibility is low but not zero, fade out.
public float probe_crush(float weight) {
    const float crush = 0.2;
    return weight < crush ? weight * (weight * weight / (crush * crush)) : weight;
}

// A radiance cache the lighting pass reads indirect diffuse light from.
// irradiance(): rgb the cosine-weighted mean radiance (E / pi) around
// `normal` at `position` (not premultiplied by coverage), a the cache's
// coverage there (0..1; the caller blends to its fallback ambient by it,
// once). `view` points from the camera to
// the surface.
public interface IRadianceCache {
    public float4 irradiance(float3 position, float3 normal, float3 view);
}

// The tier-0 probe volume behind IRadianceCache. Each level is DDGI's
// volume sample (eight probes around the biased position, weighted
// trilinearly, by wrap shading toward the probe and by the probe's
// Chebyshev visibility); the finest level covering the point wins, blended
// into the next coarser one across its fade band.
public struct ProbeVolumeCache : IRadianceCache {
    public ProbeVolumeConstants c;
    public Texture2D            irradiance_atlas; // rgb E / pi
    public Texture2D            visibility_atlas; // rg mean, mean^2 distance
    public Texture2D            probe_data;       // xyz offset (spacings), a state
    public SamplerState         linear_clamp;
    // Read only probes with history: skip those that restart this frame
    // (scrolled in, a level or global restart), whose slots still hold the
    // light of the probe that left. The probe trace reads last frame's
    // cache before this frame's blend has replaced them; the lighting pass
    // reads after it and sets false.
    public bool                 history_only;

    public float4 irradiance(float3 position, float3 normal, float3 view) {
        float3 sum = float3(0.0, 0.0, 0.0);
        float remaining = 1.0; // share not yet covered by a finer level
        for (int l = 0; l < c.info.x && remaining > 1e-3; ++l) {
            float coverage = probe_level_coverage(c, l, position);
            if (coverage <= 0.0) continue;
            sum += remaining * coverage * level_irradiance(l, position, normal, view);
            remaining *= 1.0 - coverage;
        }
        // The levels' light normalised by the share they cover, so the
        // caller's blend by that share applies it once (rgb premultiplied
        // by coverage and blended again read 1 - a + a^2 in the fade band).
        float covered = 1.0 - remaining;
        return float4(covered > 1e-4 ? sum / covered : float3(0.0, 0.0, 0.0), covered);
    }

    // One level's sample. A point with no valid probe around it (all inside
    // geometry or switched off) is dark: the level covers it, and falling
    // back to the sky there would leak it into closed rooms.
    float3 level_irradiance(int level, float3 position, float3 normal, float3 view) {
        ProbeLevel lv = c.levels[level];
        float3 lo = probe_lattice_position(c, level, int3(0, 0, 0));
        float3 biased = position + normal * lv.spacing.y - view * lv.spacing.z;
        float3 rel = (biased - lo) / lv.spacing.x;
        int3 base = clamp(int3(floor(rel)), int3(0, 0, 0), c.counts.xyz - 1);
        float3 alpha = saturate(rel - float3(base));

        float2 irr_size;
        irradiance_atlas.GetDimensions(irr_size.x, irr_size.y);
        float2 vis_size;
        visibility_atlas.GetDimensions(vis_size.x, vis_size.y);
        float3 sum = float3(0.0, 0.0, 0.0);
        float weights = 0.0;
        for (int i = 0; i < 8; ++i) {
            int3 offset = int3(i, i >> 1, i >> 2) & 1;
            int3 local = clamp(base + offset, int3(0, 0, 0), c.counts.xyz - 1);
            ProbeRef p;
            p.level = level;
            p.slot = probe_slot_of_local(c, level, local);
            float4 data = probe_data.Load(int3(probe_tile(c, p), 0));
            if (data.a > 0.5) continue; // inactive (inside geometry / nothing near)
            if (history_only && probe_restarts(c, level, local)) continue;
            float3 probe = probe_position(c, level, local, data);

            float3 trilinear = max(0.001, lerp(1.0 - alpha, alpha, float3(offset)));
            float tri = trilinear.x * trilinear.y * trilinear.z;

            float3 to_probe = normalize(probe - position);
            float wrap = (dot(to_probe, normal) + 1.0) * 0.5;
            float weight = wrap * wrap + 0.2;

            float3 biased_to_probe = probe - biased;
            float dist = length(biased_to_probe);
            float3 dir = biased_to_probe / max(dist, 1e-4);
            float2 vis_uv = probe_atlas_uv(c, p, -dir, c.atlas.y, vis_size);
            float2 moments = visibility_atlas.SampleLevel(linear_clamp, vis_uv, 0.0).rg;
            weight *= max(0.05, probe_chebyshev(c, level, dist, moments));
            weight = probe_crush(max(1e-6, weight));
            weight *= tri;

            float2 irr_uv = probe_atlas_uv(c, p, normal, c.atlas.x, irr_size);
            sum += weight * irradiance_atlas.SampleLevel(linear_clamp, irr_uv, 0.0).rgb;
            weights += weight;
        }
        return weights > 0.0 ? sum / weights : float3(0.0, 0.0, 0.0);
    }
}
