// seasonal.slang — seasonal foliage (ROADMAP R25.2).
//
// A material with MATERIAL_SEASONAL carries a ramp of four keys in its
// parameters (season_ramp, one per season at its middle: spring 0.125,
// summer 0.375, autumn 0.625, winter 0.875 of the year phase): rgb multiplies
// the base colour, alpha is the foliage density. The keys blend with the
// season weights, Hann windows one season wide that sum to 1. Each instance's
// phase is offset by its hash (season.x = spread, in years), and the surface
// is cut into leaf cells of LEAF_CELL_M in object space, each kept while its
// hash is below the density: the canopy thins cell by cell and is bare at 0.
//
// Every pass that rasterises such a surface applies the same ISeasonal at
// the same phase (the GBuffer and the shadow casters), so dropped leaves
// neither draw nor cast. Mirrors the CPU reference in
// engine/asset/material_season.hpp bit for bit in the hashes.

import material;
import demote;
__exported import pcg;

public static const float LEAF_CELL_M = 0.15;
static const float PI = 3.14159265358979;

// What a seasonal surface knows at a shading point.
public struct SeasonInput {
    public float  phase;         // the scene's year phase (< 0: no season in the scene)
    public float3 object_pos;    // object-space position (leaf cells)
    public float  instance_hash; // [0, 1), from the instance's world origin
}

public interface ISeasonal {
    // The base colour multiplier and the foliage density at the input.
    static float4 look(PbrMaterialParams p, SeasonInput s);
    // Drops the fragment where the leaves have fallen. Fragment stage only.
    static void drop(PbrMaterialParams p, SeasonInput s);
}

// No seasonal behaviour (every other material).
public struct NoSeason : ISeasonal {
    public static float4 look(PbrMaterialParams p, SeasonInput s) { return float4(1.0, 1.0, 1.0, 1.0); }
    public static void drop(PbrMaterialParams p, SeasonInput s) {}
}

float wrap01(float x) {
    float f = x - floor(x);
    return f >= 1.0 ? 0.0 : f;
}

float wrap_half(float x) { return wrap01(x + 0.5) - 0.5; }

// Hann-window weights of the four seasons (scene::season_weights).
public float4 season_weights(float phase) {
    float4 w = float4(0.0, 0.0, 0.0, 0.0);
    float p = wrap01(phase);
    [unroll]
    for (int i = 0; i < 4; ++i) {
        float d = abs(wrap_half(p - (0.125 + 0.25 * float(i))));
        if (d < 0.25) {
            float c = cos(2.0 * PI * d);
            w[i] = c * c;
        }
    }
    return w;
}

// [0, 1): the instance's hash from its world origin (centimetre cells).
public float seasonal_instance_hash(float3 origin) {
    int3 cell = int3(floor(origin * 100.0));
    return unit_floats(pcg3d(uint3(cell))).x;
}

public float seasonal_leaf_hash(float3 object_pos, float instance_hash) {
    int3 cell = int3(floor(object_pos / LEAF_CELL_M));
    uint salt = asuint(instance_hash);
    return unit_floats(pcg3d(uint3(cell) ^ uint3(salt, salt >> 8u, salt >> 16u))).x;
}

// Deciduous foliage: the ramp's colour and density at the instance's phase.
public struct SeasonalFoliage : ISeasonal {
    public static float4 look(PbrMaterialParams p, SeasonInput s) {
        if (s.phase < 0.0 || (p.flags & MATERIAL_SEASONAL) == 0) return float4(1.0, 1.0, 1.0, 1.0);
        float phase = wrap01(s.phase + (s.instance_hash - 0.5) * p.season.x);
        float4 w = season_weights(phase);
        float4 key = w.x * p.season_ramp[0] + w.y * p.season_ramp[1] + w.z * p.season_ramp[2] +
                     w.w * p.season_ramp[3];
        return float4(max(key.rgb, float3(0.0, 0.0, 0.0)), saturate(key.a));
    }
    public static void drop(PbrMaterialParams p, SeasonInput s) {
        float density = look(p, s).a;
        if (seasonal_leaf_hash(s.object_pos, s.instance_hash) >= density) {
            demote_fragment();
        }
    }
}
