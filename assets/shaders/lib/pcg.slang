// pcg.slang — pcg3d (Jarzynski & Olano 2020, "Hash Functions for GPU
// Rendering", JCGT 9(3)): a 3D -> 3D integer hash, bit-identical to
// engine::core::pcg3d (include/engine/core/pcg.hpp) for CPU references.

public uint3 pcg3d(uint3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v;
}

// The top 24 bits of each component as floats in [0, 1).
public float3 unit_floats(uint3 h) {
    return float3(h >> 8u) * (1.0 / 16777216.0);
}
