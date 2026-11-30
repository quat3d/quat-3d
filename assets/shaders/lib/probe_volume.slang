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

// Mirrors engine::renderer::GpuProbeVolume (std140, 160 bytes).
public struct ProbeVolumeConstants {
    public int4   base;      // xyz lattice coordinate of probe (0,0,0), w rays per probe
    public int4   prev_base; // xyz last frame's base, w 1 = every probe restarts
    public int4   counts;    // xyz probes per axis, w probe count
    public float4 spacing;   // x spacing m, y normal bias m, z view bias m, w hysteresis
    public float4 params;    // x max ray distance m, y intensity, z relocation, w classification
    public float4 rotation[3]; // this frame's ray rotation (columns)
    public float4 fade;      // x edge fade width m, y enabled
    public int4   atlas;     // x irradiance interior, y visibility interior, z frame
}

// Rays traced in fixed (unrotated) directions ahead of the rotated ones:
// relocation and classification read them every frame (stable decisions),
// the irradiance / distance blends skip them (Majercik 2021, sec. 5).
public static const int PROBE_FIXED_RAYS = 32;
// Probe states in the probe-data texture's alpha.
public static const float PROBE_ACTIVE = 0.0;
public static const float PROBE_INACTIVE = 1.0;
// Backface hits are stored as -0.2 x their distance (Majercik 2021): short
// enough that the distance blend treats them as nearby walls.
public static const float PROBE_BACKFACE_SCALE = 0.2;
public static const float PROBE_MISS_DISTANCE = 1.0e27;
// A ray an inactive probe skipped (the blends ignore it).
public static const float PROBE_UNTRACED = -1.0e30;

static const float PV_PI = 3.14159265358979;

int3 pv_euclid_mod(int3 a, int3 n) {
    int3 r = a % n;
    return r + select(r < 0, n, int3(0, 0, 0));
}

// The probe local coordinate whose storage slot is `slot` this frame.
public int3 probe_local_of_slot(ProbeVolumeConstants c, int3 slot) {
    return pv_euclid_mod(slot - c.base.xyz, c.counts.xyz);
}

public int3 probe_slot_of_local(ProbeVolumeConstants c, int3 local) {
    return pv_euclid_mod(c.base.xyz + local, c.counts.xyz);
}

// Row of the ray-results image (probe_linear_index on the CPU).
public uint probe_linear(ProbeVolumeConstants c, int3 slot) {
    return uint(slot.x + c.counts.x * (slot.y + c.counts.y * slot.z));
}

public int3 probe_slot_of_linear(ProbeVolumeConstants c, uint index) {
    int i = int(index);
    int x = i % c.counts.x;
    int y = (i / c.counts.x) % c.counts.y;
    int z = i / (c.counts.x * c.counts.y);
    return int3(x, y, z);
}

// Atlas tile of a slot (probe_tile on the CPU); also the probe-data texel.
public int2 probe_tile(ProbeVolumeConstants c, int3 slot) {
    return int2(slot.x + c.counts.x * slot.y, slot.z);
}

public float3 probe_lattice_position(ProbeVolumeConstants c, int3 local) {
    return float3(c.base.xyz + local) * c.spacing.x;
}

// True when probe `local` entered the volume this frame (or every probe
// restarts): its slot holds another probe's history.
public bool probe_restarts(ProbeVolumeConstants c, int3 local) {
    if (c.prev_base.w != 0) return true;
    int3 a = c.base.xyz + local;
    return any(a < c.prev_base.xyz) || any(a >= c.prev_base.xyz + c.counts.xyz);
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
    float3 d = probe_fibonacci(ray - uint(PROBE_FIXED_RAYS), uint(c.base.w));
    return normalize(c.rotation[0].xyz * d.x + c.rotation[1].xyz * d.y + c.rotation[2].xyz * d.z);
}

public uint probe_ray_columns(ProbeVolumeConstants c) {
    return uint(PROBE_FIXED_RAYS + c.base.w);
}

// Normalised atlas coordinates of direction `dir` in the tile of `slot`
// (interior `n` texels plus a one-texel border), for a bilinear sample.
public float2 probe_atlas_uv(ProbeVolumeConstants c, int3 slot, float3 dir, int n,
                             float2 atlas_size) {
    float2 oct = probe_oct_encode(dir);
    float2 tile = float2(probe_tile(c, slot) * (n + 2));
    float2 texel = tile + 1.0 + (oct * 0.5 + 0.5) * float(n);
    return texel / atlas_size;
}

// World position of probe `local` with its relocation offset (probe data
// xyz, in spacings).
public float3 probe_position(ProbeVolumeConstants c, int3 local, float4 data) {
    return probe_lattice_position(c, local) + data.xyz * c.spacing.x;
}

// How much of the probe volume covers `position`: 1 inside, fading to 0
// over the outer `fade` metres of its probe lattice.
public float probe_volume_coverage(ProbeVolumeConstants c, float3 position) {
    if (c.fade.y < 0.5) return 0.0;
    float3 lo = probe_lattice_position(c, int3(0, 0, 0));
    float3 hi = probe_lattice_position(c, c.counts.xyz - 1);
    float3 inside = min(position - lo, hi - position);
    return saturate(min(inside.x, min(inside.y, inside.z)) / max(c.fade.x, 1e-3));
}

// A radiance cache the lighting pass reads indirect diffuse light from.
// irradiance(): rgb the cosine-weighted mean radiance (E / pi) around
// `normal` at `position`, a the cache's coverage there (0..1; the caller
// blends to its fallback ambient by it). `view` points from the camera to
// the surface.
public interface IRadianceCache {
    public float4 irradiance(float3 position, float3 normal, float3 view);
}

// The tier-0 probe volume behind IRadianceCache (DDGI's volume sample:
// eight probes around the biased position, weighted trilinearly, by wrap
// shading toward the probe and by the probe's Chebyshev visibility).
public struct ProbeVolumeCache : IRadianceCache {
    public ProbeVolumeConstants c;
    public Texture2D            irradiance_atlas; // rgb E / pi
    public Texture2D            visibility_atlas; // rg mean, mean^2 distance
    public Texture2D            probe_data;       // xyz offset (spacings), a state
    public SamplerState         linear_clamp;

    public float4 irradiance(float3 position, float3 normal, float3 view) {
        // Fade to the fallback over the outer `fade` metres of the volume.
        float coverage = probe_volume_coverage(c, position);
        if (coverage <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);
        float3 lo = probe_lattice_position(c, int3(0, 0, 0));

        float3 bias = normal * c.spacing.y - view * c.spacing.z;
        float3 biased = position + bias;
        float3 rel = (biased - lo) / c.spacing.x;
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
            int3 slot = probe_slot_of_local(c, local);
            float4 data = probe_data.Load(int3(probe_tile(c, slot), 0));
            if (data.a > 0.5) continue; // inactive (inside geometry / nothing near)
            float3 probe = probe_position(c, local, data);

            float3 trilinear = max(0.001, lerp(1.0 - alpha, alpha, float3(offset)));
            float tri = trilinear.x * trilinear.y * trilinear.z;

            float3 to_probe = normalize(probe - position);
            float wrap = (dot(to_probe, normal) + 1.0) * 0.5;
            float weight = wrap * wrap + 0.2;

            float3 biased_to_probe = probe - biased;
            float dist = length(biased_to_probe);
            float3 dir = biased_to_probe / max(dist, 1e-4);
            float2 vis_uv = probe_atlas_uv(c, slot, -dir, c.atlas.y, vis_size);
            float2 moments = visibility_atlas.SampleLevel(linear_clamp, vis_uv, 0.0).rg;
            float chebyshev = 1.0;
            if (dist > moments.x) {
                float variance = abs(moments.x * moments.x - moments.y);
                float d = dist - moments.x;
                chebyshev = variance / (variance + d * d);
                chebyshev = max(chebyshev * chebyshev * chebyshev, 0.0);
            }
            weight *= max(0.05, chebyshev);
            weight = max(1e-6, weight);
            // Crush tiny weights (DDGI): leaks through thin walls fade out.
            const float crush = 0.2;
            if (weight < crush) weight *= weight * weight / (crush * crush);
            weight *= tri;

            float2 irr_uv = probe_atlas_uv(c, slot, normal, c.atlas.x, irr_size);
            sum += weight * irradiance_atlas.SampleLevel(linear_clamp, irr_uv, 0.0).rgb;
            weights += weight;
        }
        // No valid probe around the point (all inside geometry or
        // switched off): the volume still covers it, and says it is dark —
        // falling back to the sky here would leak it into closed rooms.
        if (weights <= 0.0) return float4(0.0, 0.0, 0.0, coverage);
        return float4(sum / weights, coverage);
    }
}
