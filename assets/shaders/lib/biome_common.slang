// biome_common.slang — biome candidate placement (ROADMAP R14.4), the twin of
// the CPU reference src/scene/biome_place.cpp: same lattice, hash, rules,
// competition and look, operation for operation (change both together).
//
// Candidates: one per world-space lattice cell, jittered inside it with a
// min-spacing margin (Cook, "Stochastic Sampling in Computer Graphics", ACM
// TOG 5(1), 1986); all randomness from pcg4d of (seed, recipe key, cell)
// (Jarzynski & Olano, "Hash Functions for GPU Rendering", JCGT 9(3), 2020);
// kept by a uniform draw under the product of the rule weights (van Muijden,
// "GPU-Based Procedural Placement in Horizon Zero Dawn", GDC 2017).
//
// Load with ShaderLoadOptions::strict_float (no contraction). Every division
// and square root goes through det_float's det_rcp / det_rsqrt (Vulkan does
// not round the built-ins correctly, #392), so placements match the CPU bit
// for bit (tests/render/biome_place_gpu_test.cpp). Per-recipe values the
// CPU derives once (cell size, cosines, bearings) arrive in BiomeRecipeGpu.

// Per-recipe constants: engine::scene::BiomeRecipeConstants (192 bytes).
public struct BiomeRecipeGpu {
    public uint   key;
    public uint   flags;
    public float  cell;
    public float  margin;
    public float  span;
    public int    priority;
    public float  clearance;
    public float  cluster_scale;
    public float4 height_range;   // min, max, soft, cluster strength
    public float4 slope_cos;      // cos min, cos max, cos(min - soft), cos(max + soft)
    public float4 aspect_rule;    // facing (sin, cos), min_alignment, soft
    public float4 tree_line_rule; // cos flat, altitude, falloff, aspect shift
    public float4 warm_scale;     // warm (sin, cos), scale lo, scale hi
    public float4 look;           // align_to_normal, base_offset, slope soft, 0
    public float4 fields[4];      // flow, deposition, wear, curvature: min, max, soft, 0
};

public static const uint BIOME_HEIGHT = 1u << 0u;
public static const uint BIOME_SLOPE = 1u << 1u;
public static const uint BIOME_ASPECT = 1u << 2u;
public static const uint BIOME_TREE_LINE = 1u << 3u;
public static const uint BIOME_FLOW = 1u << 4u;
public static const uint BIOME_DEPOSITION = 1u << 5u;
public static const uint BIOME_WEAR = 1u << 6u;
public static const uint BIOME_CURVATURE = 1u << 7u;
public static const uint BIOME_CLUSTER = 1u << 8u;
public static const uint BIOME_RANDOM_YAW = 1u << 9u;
public static const uint BIOME_PLACEABLE = 1u << 10u;

import det_float;

static const uint k_salt_candidate = 0x9E3779B9u;
static const uint k_salt_cluster = 0x7F4A7C15u;

// pcg4d (Jarzynski & Olano 2020); engine::scene::biome_pcg4d.
public uint4 biome_pcg4d(uint4 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    v = v ^ (v >> 16u);
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    return v;
}

// [0, 1) from the top 24 bits (exact in a float).
public float biome_unit(uint bits) {
    return float(bits >> 8u) * (1.0 / 16777216.0);
}

// engine::scene::turn_sincos: (sin, cos) of `turns` full turns, by a
// quarter-turn reduction and Taylor series to x^11 / x^12.
public float2 biome_turn_sincos(float turns) {
    if (isinf(turns) || isnan(turns)) return float2(0.0, 1.0);
    const float r = turns - floor(turns);
    const float r4 = r * 4.0;
    const float qf = floor(r4 + 0.5);
    const float f = r4 - qf;
    const int q = int(qf) & 3;
    const float half_pi = 1.57079632679489662;
    const float x = f * half_pi;
    const float x2 = x * x;
    float s = 1.0 / 39916800.0;
    s = s * -x2 + 1.0 / 362880.0;
    s = s * -x2 + 1.0 / 5040.0;
    s = s * -x2 + 1.0 / 120.0;
    s = s * -x2 + 1.0 / 6.0;
    s = s * -x2 + 1.0;
    const float sin_x = s * x;
    float c = 1.0 / 479001600.0;
    c = c * -x2 + 1.0 / 3628800.0;
    c = c * -x2 + 1.0 / 40320.0;
    c = c * -x2 + 1.0 / 720.0;
    c = c * -x2 + 1.0 / 24.0;
    c = c * -x2 + 0.5;
    c = c * -x2 + 1.0;
    const float cos_x = c;
    if (q == 0) return float2(sin_x, cos_x);
    if (q == 1) return float2(cos_x, -sin_x);
    if (q == 2) return float2(-sin_x, -cos_x);
    return float2(-cos_x, sin_x);
}

float biome_smoothstep01(float t) {
    t = clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

float biome_range_weight(float4 r, float v) {
    const float lo = r.x;
    const float hi = r.y;
    const float soft = r.z;
    if (v < lo) return soft > 0.0 ? biome_smoothstep01((v - (lo - soft)) * det_rcp(soft)) : 0.0;
    if (v > hi) return soft > 0.0 ? 1.0 - biome_smoothstep01((v - hi) * det_rcp(soft)) : 0.0;
    return 1.0;
}

float biome_slope_weight(float4 c, float soft, float cos_slope) {
    const float c_min = c.x;
    const float c_max = c.y;
    if (cos_slope > c_min) {
        if (!(soft > 0.0)) return 0.0;
        return 1.0 - biome_smoothstep01((cos_slope - c_min) * det_rcp(max(c.z - c_min, 1e-6)));
    }
    if (cos_slope < c_max) {
        if (!(soft > 0.0)) return 0.0;
        return 1.0 - biome_smoothstep01((c_max - cos_slope) * det_rcp(max(c_max - c.w, 1e-6)));
    }
    return 1.0;
}

float biome_cluster_noise(uint seed, uint key, float scale, float2 xz) {
    const float2 p = xz * det_rcp(scale);
    const float fx = floor(p.x);
    const float fz = floor(p.y);
    const int ix = int(fx);
    const int iz = int(fz);
    const uint salt = key ^ k_salt_cluster;
    const float c00 = biome_unit(biome_pcg4d(uint4(seed, salt, asuint(ix), asuint(iz))).x);
    const float c10 = biome_unit(biome_pcg4d(uint4(seed, salt, asuint(ix + 1), asuint(iz))).x);
    const float c01 = biome_unit(biome_pcg4d(uint4(seed, salt, asuint(ix), asuint(iz + 1))).x);
    const float c11 = biome_unit(biome_pcg4d(uint4(seed, salt, asuint(ix + 1), asuint(iz + 1))).x);
    const float tx = biome_smoothstep01(p.x - fx);
    const float tz = biome_smoothstep01(p.y - fz);
    const float a = c00 + (c10 - c00) * tx;
    const float b = c01 + (c11 - c01) * tx;
    return a + (b - a) * tz;
}

// The ground under a candidate, as the rules read it.
public struct BiomeGroundSample {
    public float  height;
    public float3 normal;
    public float4 fields;
    public bool   has_fields;
};

// engine::scene::biome_weight.
public float biome_weight(BiomeRecipeGpu r, uint seed, float2 xz, BiomeGroundSample g) {
    float w = (r.flags & BIOME_HEIGHT) != 0u ? biome_range_weight(r.height_range, g.height) : 1.0;
    if (!(w > 0.0)) return 0.0;
    const float cos_slope = clamp(g.normal.y, -1.0, 1.0);
    if ((r.flags & BIOME_SLOPE) != 0u) w *= biome_slope_weight(r.slope_cos, r.look.z, cos_slope);
    const float2 lean = float2(g.normal.x, g.normal.z);
    const float lean2 = lean.x * lean.x + lean.y * lean.y;
    const float2 downhill = lean2 > 1e-12 ? lean * det_rsqrt(lean2) : float2(0.0);
    if ((r.flags & BIOME_ASPECT) != 0u && cos_slope < r.tree_line_rule.x) {
        const float align = downhill.x * r.aspect_rule.x + downhill.y * r.aspect_rule.y;
        const float min_alignment = r.aspect_rule.z;
        const float soft = r.aspect_rule.w;
        if (align < min_alignment) {
            w *= soft > 0.0 ? biome_smoothstep01((align - (min_alignment - soft)) * det_rcp(soft)) : 0.0;
        }
    }
    if ((r.flags & BIOME_TREE_LINE) != 0u) {
        const float sin2 = 1.0 - cos_slope * cos_slope;
        const float sin_slope = sin2 > 1e-30 ? sin2 * det_rsqrt(sin2) : 0.0;
        const float facing_warm = downhill.x * r.warm_scale.x + downhill.y * r.warm_scale.y;
        const float line = r.tree_line_rule.y + r.tree_line_rule.w * facing_warm * sin_slope;
        if (g.height >= line) return 0.0;
        const float falloff = r.tree_line_rule.z;
        if (falloff > 0.0) w *= 1.0 - biome_smoothstep01((g.height - (line - falloff)) * det_rcp(falloff));
    }
    if (g.has_fields) {
        if ((r.flags & BIOME_FLOW) != 0u) w *= biome_range_weight(r.fields[0], g.fields.x);
        if ((r.flags & BIOME_DEPOSITION) != 0u) w *= biome_range_weight(r.fields[1], g.fields.y);
        if ((r.flags & BIOME_WEAR) != 0u) w *= biome_range_weight(r.fields[2], g.fields.z);
        if ((r.flags & BIOME_CURVATURE) != 0u) w *= biome_range_weight(r.fields[3], g.fields.w);
    }
    if ((r.flags & BIOME_CLUSTER) != 0u) {
        const float s = r.height_range.w;
        w *= 1.0 - s + s * biome_cluster_noise(seed, r.key, r.cluster_scale, xz);
    }
    return clamp(w, 0.0, 1.0);
}

// A lattice cell's candidate: its world XZ and hash.
public struct BiomeCandidate {
    public float2 xz;
    public uint4  hash;
};

public BiomeCandidate biome_candidate(uint seed, BiomeRecipeGpu r, int ix, int iz) {
    BiomeCandidate c;
    c.hash = biome_pcg4d(uint4(seed, r.key ^ k_salt_candidate, asuint(ix), asuint(iz)));
    c.xz = float2(float(ix) * r.cell + r.margin + r.span * biome_unit(c.hash.x),
                  float(iz) * r.cell + r.margin + r.span * biome_unit(c.hash.y));
    return c;
}

// floor(v / cell) as an integer cell index.
public int biome_cell_index(float v, float cell) {
    return int(floor(v * det_rcp(cell)));
}

// ---- Ground -----------------------------------------------------------------

// One resident tile as the ground sampler sees it: engine::terrain::Heightmap
// at world `origin` (y: the anchor height added to its heights).
public struct BiomeTile {
    public float3 origin;
    public float  size;          // tile_size_m
    public float  inv_texel;     // 1 / metres_per_texel()
    public float  texel;         // metres_per_texel()
    public int    top;           // resolution - 1
    public uint   has_fields;    // vista tile with erosion fields
};

// Where the tiles' texels live: the CDLOD height pages in the pass, plain
// buffers in a test.
public interface IBiomeTiles {
    // The resident tile owning world `xz` (half-open squares); false if none.
    bool owner(float2 xz, out BiomeTile tile, out uint slot);
    float height_texel(uint slot, int x, int z); // clamped by the caller
    float4 field_texel(uint slot, int x, int z); // decoded, 0..1
};

// Heightmap::at / sample, operation for operation (glm::mix is
// x * (1 - a) + y * a); the normal as biome_sample_ground on the CPU.
float biome_at<T : IBiomeTiles>(T tiles, uint slot, BiomeTile t, int x, int z) {
    return tiles.height_texel(slot, clamp(x, 0, t.top), clamp(z, 0, t.top));
}

float biome_mix(float x, float y, float a) {
    return x * (1.0 - a) + y * a;
}

float biome_sample_height<T : IBiomeTiles>(T tiles, uint slot, BiomeTile t, float x_m, float z_m) {
    const float fx = clamp(x_m * t.inv_texel, 0.0, float(t.top));
    const float fz = clamp(z_m * t.inv_texel, 0.0, float(t.top));
    const int x0 = int(fx);
    const int z0 = int(fz);
    const float tx = fx - float(x0);
    const float tz = fz - float(z0);
    const float h00 = biome_at(tiles, slot, t, x0, z0);
    const float h10 = biome_at(tiles, slot, t, x0 + 1, z0);
    const float h01 = biome_at(tiles, slot, t, x0, z0 + 1);
    const float h11 = biome_at(tiles, slot, t, x0 + 1, z0 + 1);
    return biome_mix(biome_mix(h00, h10, tx), biome_mix(h01, h11, tx), tz);
}

float4 biome_field_at<T : IBiomeTiles>(T tiles, uint slot, BiomeTile t, int x, int z) {
    return tiles.field_texel(slot, clamp(x, 0, t.top), clamp(z, 0, t.top));
}

// engine::scene::biome_sample_ground on the tile owning the point.
public BiomeGroundSample biome_sample_ground<T : IBiomeTiles>(T tiles, uint slot, BiomeTile t, float2 xz) {
    BiomeGroundSample g;
    const float2 local = xz - float2(t.origin.x, t.origin.z);
    g.height = t.origin.y + biome_sample_height(tiles, slot, t, local.x, local.y);
    const float step = t.texel;
    const float hl = biome_sample_height(tiles, slot, t, local.x - step, local.y);
    const float hr = biome_sample_height(tiles, slot, t, local.x + step, local.y);
    const float hd = biome_sample_height(tiles, slot, t, local.x, local.y - step);
    const float hu = biome_sample_height(tiles, slot, t, local.x, local.y + step);
    const float3 n = float3(hl - hr, 2.0 * step, hd - hu);
    g.normal = n * det_rsqrt((n.x * n.x + n.y * n.y) + n.z * n.z);
    g.fields = float4(0.0);
    g.has_fields = t.has_fields != 0u;
    if (g.has_fields) {
        const float top = float(t.top);
        const float fx = clamp(local.x * t.inv_texel, 0.0, top);
        const float fz = clamp(local.y * t.inv_texel, 0.0, top);
        const int x0 = int(floor(fx));
        const int z0 = int(floor(fz));
        const float tx = fx - float(x0);
        const float tz = fz - float(z0);
        const float4 f00 = biome_field_at(tiles, slot, t, x0, z0);
        const float4 f10 = biome_field_at(tiles, slot, t, x0 + 1, z0);
        const float4 f01 = biome_field_at(tiles, slot, t, x0, z0 + 1);
        const float4 f11 = biome_field_at(tiles, slot, t, x0 + 1, z0 + 1);
        const float4 a = f00 + (f10 - f00) * tx;
        const float4 b = f01 + (f11 - f01) * tx;
        g.fields = a + (b - a) * tz;
    }
    return g;
}

// ---- Competition ----------------------------------------------------------------

public static const uint BIOME_CLEAR = 0u;
public static const uint BIOME_BEATEN = 1u;
public static const uint BIOME_PENDING = 2u;

// engine::scene contest(): BIOME_BEATEN when a higher-priority candidate kept
// by its own rules stands within its recipe's clearance of `xz`.
public uint biome_contest<T : IBiomeTiles>(T tiles, StructuredBuffer<BiomeRecipeGpu> recipes, uint recipe_count,
                                           uint seed, uint index, float2 xz) {
    const int self_priority = recipes[index].priority;
    bool pending = false;
    for (uint j = 0u; j < recipe_count; ++j) {
        const BiomeRecipeGpu other = recipes[j];
        if (j == index || other.priority <= self_priority) continue;
        const float radius = other.clearance;
        if (!(radius > 0.0)) continue;
        const int x0 = biome_cell_index(xz.x - radius, other.cell);
        const int x1 = biome_cell_index(xz.x + radius, other.cell);
        const int z0 = biome_cell_index(xz.y - radius, other.cell);
        const int z1 = biome_cell_index(xz.y + radius, other.cell);
        for (int iz = z0; iz <= z1; ++iz) {
            for (int ix = x0; ix <= x1; ++ix) {
                const BiomeCandidate c = biome_candidate(seed, other, ix, iz);
                const float2 d = c.xz - xz;
                if (!(d.x * d.x + d.y * d.y < radius * radius)) continue;
                BiomeTile t;
                uint slot;
                if (!tiles.owner(c.xz, t, slot)) {
                    pending = true;
                    continue;
                }
                const float w = biome_weight(other, seed, c.xz, biome_sample_ground(tiles, slot, t, c.xz));
                if (biome_unit(c.hash.z) < w) return BIOME_BEATEN;
            }
        }
    }
    return pending ? BIOME_PENDING : BIOME_CLEAR;
}

// ---- The look ----------------------------------------------------------------------

float4 biome_quat_mul(float4 p, float4 q) { // (x, y, z, w), Hamilton product as glm
    return float4(p.w * q.x + p.x * q.w + p.y * q.z - p.z * q.y,
                  p.w * q.y + p.y * q.w + p.z * q.x - p.x * q.z,
                  p.w * q.z + p.z * q.w + p.x * q.y - p.y * q.x,
                  p.w * q.w - p.x * q.x - p.y * q.y - p.z * q.z);
}

// tilt_from_y of biome_place.cpp: the shortest arc taking +Y to unit `up`.
float4 biome_tilt_from_y(float3 up) {
    const float w = 1.0 + up.y;
    if (w < 1e-6) return float4(1.0, 0.0, 0.0, 0.0);
    const float x = up.z;
    const float z = -up.x;
    const float inv = det_rsqrt(w * w + x * x + z * z);
    return float4(x * inv, 0.0, z * inv, w * inv);
}

// A placement: world position, rotation (x, y, z, w) and uniform scale.
public struct BiomePlacementGpu {
    public float3 position;
    public float  scale;
    public float4 rotation;
};

// engine::scene::biome_placement.
public BiomePlacementGpu biome_placement(BiomeRecipeGpu r, uint4 hash, float3 ground, float3 normal) {
    const uint4 d = biome_pcg4d(hash);
    BiomePlacementGpu p;
    p.scale = r.warm_scale.z + (r.warm_scale.w - r.warm_scale.z) * biome_unit(d.x);
    const float a = r.look.x;
    const float3 v = float3(0.0, 1.0, 0.0) + (normal - float3(0.0, 1.0, 0.0)) * a;
    const float l2 = (v.x * v.x + v.y * v.y) + v.z * v.z;
    const float3 up = l2 > 1e-12 ? v * det_rsqrt(l2) : float3(0.0, 1.0, 0.0);
    float4 yaw = float4(0.0, 0.0, 0.0, 1.0);
    if ((r.flags & BIOME_RANDOM_YAW) != 0u) {
        const float2 sc = biome_turn_sincos(biome_unit(d.y) * 0.5);
        yaw = float4(0.0, sc.x, 0.0, sc.y);
    }
    p.rotation = biome_quat_mul(biome_tilt_from_y(up), yaw);
    p.position = ground + up * (r.look.y * p.scale);
    return p;
}
