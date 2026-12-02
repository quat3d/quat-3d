// gi_voxels.slang — the tier-0 GI tracer's voxel scene (R15.1): a volume of
// voxels around the probe volume holding the surfaces' mean diffuse albedo,
// normal and emission, voxelised in compute from the frame's meshes
// (gi_voxelize.slang) and the terrain (gi_voxelize_terrain.slang), and the
// ray march through it the probes trace with.
//
// References:
//   * Amanatides, Woo, "A Fast Voxel Traversal Algorithm for Ray Tracing",
//     Eurographics 1987 (the 3D-DDA below).
//   * Schwarz, Seidel, "Fast Parallel Surface and Solid Voxelization on
//     GPUs", SIGGRAPH Asia 2010 (conservative triangle / box overlap: the
//     plane test plus the three edge-function projections).
//   * Crassin, Green, "Octree-Based Sparse Voxelization Using the GPU
//     Hardware Rasterizer", OpenGL Insights 2012 (averaging voxel attributes
//     with integer atomics, so the result does not depend on the order
//     triangles land in).
//
// CPU reference of the volume's placement: voxel_volume_for in
// engine/renderer/probe_grid.hpp.

// One cascade level of the voxel scene (mirrors
// engine::renderer::GpuVoxelScene, std140, 96 bytes). Levels share the
// volume images, stacked along z (`dims.w` is this level's first z slice),
// and the accumulation buffer (they voxelise one after another).
public struct VoxelSceneConstants {
    public int4   base;  // xyz lattice voxel of the volume's minimum corner, w voxel count
    public int4   dims;  // xyz voxels per axis, w this level's z offset in the images
    public float4 voxel; // x voxel size m, y 1 / voxel size
    public float4 terrain_albedo; // rgb the terrain's mean diffuse albedo
    // The voxels this voxelisation rebuilds (inclusive, volume indices): the
    // whole volume, or the region around the draws that changed.
    public int4   clip_lo;
    public int4   clip_hi;
}

public static const int VOXEL_MAX_LEVELS = 3;

// The cascade (mirrors engine::renderer::GpuVoxelCascade, 304 bytes).
public struct VoxelCascadeConstants {
    public VoxelSceneConstants levels[VOXEL_MAX_LEVELS];
    public int4                info; // x levels
}

// Accumulation record per voxel (uints): albedo sums (x 255), coverage
// count, normal sums (x 127, signed), emission sums (x 64), surface
// position sums (offset in the voxel, 0..1, x 255).
public static const uint VOXEL_ACCUM_STRIDE = 13;
public static const float VOXEL_POSITION_SCALE = 255.0;
// A voxel's surfaces form one plane only when their normals agree this well
// (the mean normal's length); others (both sides of a thin wall, a box
// edge) are hit where the ray enters them.
public static const float VOXEL_PLANE_COHERENCE = 0.9;
// How far (voxels) a point may lie in front of a voxel's stored plane and
// still count as on it: the bound on the error of dot(p - q, n) from storage.
// The plane point q is stored to 0.5 / VOXEL_POSITION_SCALE per axis, at most
// 0.5 / 255 x |n|_1 <= 0.87 / 255 along n. The normal is RGBA8_UNORM with a
// x 0.5 + 0.5 bias, so a 0 component sits on the 127.5 tie and either
// neighbour is a valid conversion (+-1 / 255 per component, which is the
// lavapipe / NVIDIA L4 difference of #389), at most 1 / 255 x |p - q|_1 <=
// 3 / 255 for p anywhere in the voxel. Total ~3.9 / 255, rounded up to 4 / 255.
// This is ~1.6 % of a voxel: it switches off only probes that touch a
// surface and cannot hide a leak. (Storing normals in an SNORM view, where 0
// is exact, would remove the tie term.)
public static const float VOXEL_PLANE_EPSILON = 4.0 / 255.0;
public static const float VOXEL_ALBEDO_SCALE = 255.0;
public static const float VOXEL_NORMAL_SCALE = 127.0;
public static const float VOXEL_EMISSION_SCALE = 64.0;

public float3 voxel_min_corner(VoxelSceneConstants v) {
    return float3(v.base.xyz) * v.voxel.x;
}

public uint voxel_linear(VoxelSceneConstants v, int3 p) {
    return uint(p.x + v.dims.x * (p.y + v.dims.y * p.z));
}

public bool voxel_inside(VoxelSceneConstants v, int3 p) {
    return all(p >= 0) && all(p < v.dims.xyz);
}

// Conservative triangle / axis-aligned box overlap (Schwarz & Seidel 2010):
// the box [p, p + dp] against the triangle (v0, v1, v2) with normal n.
public struct TriangleBoxTest {
    public float3 n;
    public float  d1;
    public float  d2;
    public float2 ne_xy[3];
    public float  de_xy[3];
    public float2 ne_yz[3];
    public float  de_yz[3];
    public float2 ne_zx[3];
    public float  de_zx[3];

    [mutating]
    public void setup(float3 v0, float3 v1, float3 v2, float3 dp) {
        float3 e[3] = { v1 - v0, v2 - v1, v0 - v2 };
        float3 v[3] = { v0, v1, v2 };
        n = cross(e[0], e[1]);
        float3 c = float3(n.x > 0.0 ? dp.x : 0.0, n.y > 0.0 ? dp.y : 0.0, n.z > 0.0 ? dp.z : 0.0);
        d1 = dot(n, c - v0);
        d2 = dot(n, (dp - c) - v0);
        float sz = n.z >= 0.0 ? 1.0 : -1.0;
        float sx = n.x >= 0.0 ? 1.0 : -1.0;
        float sy = n.y >= 0.0 ? 1.0 : -1.0;
        for (int i = 0; i < 3; ++i) {
            ne_xy[i] = float2(-e[i].y, e[i].x) * sz;
            de_xy[i] = -dot(ne_xy[i], v[i].xy) + max(0.0, dp.x * ne_xy[i].x) + max(0.0, dp.y * ne_xy[i].y);
            ne_yz[i] = float2(-e[i].z, e[i].y) * sx;
            de_yz[i] = -dot(ne_yz[i], v[i].yz) + max(0.0, dp.y * ne_yz[i].x) + max(0.0, dp.z * ne_yz[i].y);
            ne_zx[i] = float2(-e[i].x, e[i].z) * sy;
            de_zx[i] = -dot(ne_zx[i], v[i].zx) + max(0.0, dp.z * ne_zx[i].x) + max(0.0, dp.x * ne_zx[i].y);
        }
    }

    public bool overlaps(float3 p) {
        float np = dot(n, p);
        if ((np + d1) * (np + d2) > 0.0) return false;
        for (int i = 0; i < 3; ++i) {
            if (dot(ne_xy[i], p.xy) + de_xy[i] < 0.0) return false;
            if (dot(ne_yz[i], p.yz) + de_yz[i] < 0.0) return false;
            if (dot(ne_zx[i], p.zx) + de_zx[i] < 0.0) return false;
        }
        return true;
    }
}

// Adds one surface sample to voxel `p`'s accumulation record.
// `offset`: the surface point the sample stands for, in the voxel (0..1 per
// axis): the mean of them places the voxel's surface plane, so rays are not
// stopped by the part of a conservatively voxelised cell the surface does
// not reach.
public void voxel_accumulate(RWByteAddressBuffer accum, VoxelSceneConstants v, int3 p,
                             float3 albedo, float3 normal, float3 emission, float3 offset) {
    uint at = voxel_linear(v, p) * VOXEL_ACCUM_STRIDE * 4;
    uint3 a = uint3(saturate(albedo) * VOXEL_ALBEDO_SCALE + 0.5);
    int3 nq = int3(round(clamp(normal, -1.0, 1.0) * VOXEL_NORMAL_SCALE));
    uint3 e = uint3(min(max(emission, 0.0), 1000.0) * VOXEL_EMISSION_SCALE + 0.5);
    accum.InterlockedAdd(at + 0, a.x);
    accum.InterlockedAdd(at + 4, a.y);
    accum.InterlockedAdd(at + 8, a.z);
    accum.InterlockedAdd(at + 12, 1u);
    accum.InterlockedAdd(at + 16, asuint(nq.x));
    accum.InterlockedAdd(at + 20, asuint(nq.y));
    accum.InterlockedAdd(at + 24, asuint(nq.z));
    if (any(e > 0)) {
        accum.InterlockedAdd(at + 28, e.x);
        accum.InterlockedAdd(at + 32, e.y);
        accum.InterlockedAdd(at + 36, e.z);
    }
    uint3 q = uint3(saturate(offset) * VOXEL_POSITION_SCALE + 0.5);
    accum.InterlockedAdd(at + 40, q.x);
    accum.InterlockedAdd(at + 44, q.y);
    accum.InterlockedAdd(at + 48, q.z);
}

// A ray's first solid voxel. `backface`: the ray started inside solid voxels
// (t is then the distance at which it leaves them) or entered a voxel whose
// surfaces face away from it.
public struct VoxelHit {
    public bool   hit;
    public bool   backface;
    public float  t;
    public int3   voxel;
    public float3 face_normal; // the voxel face the ray entered through
}

// Distance (m) along unit `dir` from `origin` at which the ray leaves the
// volume (0 when it never is inside it ahead).
public float voxel_exit_distance(VoxelSceneConstants v, float3 origin, float3 dir) {
    float3 lo = voxel_min_corner(v);
    float3 hi = lo + float3(v.dims.xyz) * v.voxel.x;
    float3 inv = float3(dir.x != 0.0 ? 1.0 / dir.x : 1e30, dir.y != 0.0 ? 1.0 / dir.y : 1e30,
                        dir.z != 0.0 ? 1.0 / dir.z : 1e30);
    float3 t0 = (lo - origin) * inv;
    float3 t1 = (hi - origin) * inv;
    float3 tmax = max(t0, t1);
    return max(min(tmax.x, min(tmax.y, tmax.z)), 0.0);
}

// Texel of voxel `p` of level `v` in the stacked volume images.
public int3 voxel_texel(VoxelSceneConstants v, int3 p) {
    return int3(p.x, p.y, p.z + v.dims.w);
}

// Voxel `p` is solid when its resolved albedo's alpha is set.
public bool voxel_solid(VoxelSceneConstants v, Texture3D<float4> albedo, int3 p) {
    return albedo.Load(int4(voxel_texel(v, p), 0)).a > 0.5;
}

// 3D-DDA (Amanatides & Woo 1987) from `origin` along unit `dir` up to
// `t_max` metres. Rays starting outside the volume begin where they enter it.
// A solid voxel whose surfaces agree (a coherent normal) holds a plane
// through their mean position: the ray hits the voxel where it crosses that
// plane inside it (or where it enters it already behind the plane), so the
// empty part of a conservatively voxelised
// cell stops nothing and hit distances are those of the surface, not of the
// voxel's face (otherwise a floor 0.1 m into a 0.5 m voxel stands 0.4 m too
// high, and points just above it read as occluded). Voxels holding
// surfaces facing several ways (both sides of a thin wall) are hit at entry.
// `t_min` (m) starts the march further along the ray (a ray continuing
// in a coarser level from where it left a finer one); such a ray never
// counts as starting inside geometry.
public VoxelHit voxel_march_from(VoxelSceneConstants v, Texture3D<float4> albedo,
                                 Texture3D<float4> normals, Texture3D<float4> positions,
                                 float3 origin, float3 dir, float t_min, float t_max) {
    VoxelHit h;
    h.hit = false;
    h.backface = false;
    h.t = t_max;
    h.voxel = int3(0, 0, 0);
    h.face_normal = -dir;

    float inv_size = v.voxel.y;
    float3 o = (origin - voxel_min_corner(v)) * inv_size; // voxel units
    float3 dims = float3(v.dims.xyz);
    float3 inv = float3(dir.x != 0.0 ? 1.0 / dir.x : 1e30, dir.y != 0.0 ? 1.0 / dir.y : 1e30,
                        dir.z != 0.0 ? 1.0 / dir.z : 1e30);
    float3 t0 = (float3(0.0, 0.0, 0.0) - o) * inv;
    float3 t1 = (dims - o) * inv;
    float t_enter = max(max(min(t0.x, t1.x), min(t0.y, t1.y)),
                        max(min(t0.z, t1.z), max(t_min, 0.0) * inv_size));
    float t_exit = min(min(max(t0.x, t1.x), max(t0.y, t1.y)), max(t0.z, t1.z));
    float t_limit = min(t_exit, t_max * inv_size);
    if (t_enter >= t_limit) return h;

    float3 p = o + dir * t_enter;
    int3 cell = clamp(int3(floor(p)), int3(0, 0, 0), v.dims.xyz - 1);
    int3 step = int3(dir.x > 0.0 ? 1 : -1, dir.y > 0.0 ? 1 : -1, dir.z > 0.0 ? 1 : -1);
    float3 next = float3(cell + max(step, int3(0, 0, 0)));
    float3 t_next = float3(dir.x != 0.0 ? (next.x - o.x) * inv.x : 1e30,
                           dir.y != 0.0 ? (next.y - o.y) * inv.y : 1e30,
                           dir.z != 0.0 ? (next.z - o.z) * inv.z : 1e30);
    float3 t_delta = abs(inv);
    // The entry face: the axis whose slab the ray entered last.
    float3 t_in = min(t0, t1);
    int axis = t_in.x >= t_in.y ? (t_in.x >= t_in.z ? 0 : 2) : (t_in.y >= t_in.z ? 1 : 2);
    float t = t_enter;

    // Starting inside geometry: in a solid voxel without a plane, or behind
    // its plane.
    bool inside_solid = false;
    if (t_enter <= 0.0 && voxel_solid(v, albedo, cell)) {
        float3 n = normals.Load(int4(voxel_texel(v, cell), 0)).xyz * 2.0 - 1.0;
        float coherence = length(n);
        float3 q = float3(cell) + positions.Load(int4(voxel_texel(v, cell), 0)).xyz;
        // A start within VOXEL_PLANE_EPSILON of the stored plane is on the
        // surface, where the sign of its distance is rounding noise (#389).
        // On the surface counts as inside, so such a probe is switched off
        // rather than seeing half the surface beneath it.
        inside_solid = coherence <= VOXEL_PLANE_COHERENCE ||
                       dot(o - q, n) < coherence * VOXEL_PLANE_EPSILON;
    }
    int max_steps = v.dims.x + v.dims.y + v.dims.z;
    for (int i = 0; i < max_steps; ++i) {
        bool solid = voxel_solid(v, albedo, cell);
        float t_out = min(t_next.x, min(t_next.y, t_next.z));
        if (inside_solid) {
            if (!solid) {
                // Left the geometry the ray started in: a back face.
                h.hit = true;
                h.backface = true;
                h.t = t * v.voxel.x;
                h.voxel = cell;
                return h;
            }
        } else if (solid) {
            float3 n = normals.Load(int4(voxel_texel(v, cell), 0)).xyz * 2.0 - 1.0;
            float coherence = length(n);
            if (coherence > VOXEL_PLANE_COHERENCE) {
                n /= coherence;
                float3 q = float3(cell) + positions.Load(int4(voxel_texel(v, cell), 0)).xyz;
                float denom = dot(dir, n);
                // Conservative: the ray passes only when it stays in front of
                // the plane through the whole voxel. Neighbouring voxels'
                // planes differ slightly, so a ray already behind this one
                // where it enters slipped past a neighbour's: it hits here,
                // at the entry. A ray crossing the plane hits at the
                // crossing, a back face when it leaves the surface's back.
                float s_in = dot(o + dir * t - q, n);
                float s_out = dot(o + dir * t_out - q, n);
                if (s_in < 0.0 || s_out < 0.0) {
                    bool crosses = (s_in < 0.0) != (s_out < 0.0);
                    float tp = crosses ? clamp(dot(q - o, n) / denom, t, t_out) : t;
                    h.hit = true;
                    h.t = tp * v.voxel.x;
                    h.voxel = cell;
                    h.face_normal = denom < 0.0 ? n : -n;
                    h.backface = crosses && denom > 0.25;
                    return h;
                }
                // The ray passes this voxel without crossing its surface.
            } else {
                h.hit = true;
                h.t = t * v.voxel.x;
                h.voxel = cell;
                float3 fn = float3(0.0, 0.0, 0.0);
                fn[axis] = -float(step[axis]);
                h.face_normal = fn;
                return h;
            }
        }
        // Step to the next voxel along the axis whose boundary is nearest.
        if (t_next.x < t_next.y && t_next.x < t_next.z) {
            axis = 0;
        } else if (t_next.y < t_next.z) {
            axis = 1;
        } else {
            axis = 2;
        }
        t = t_next[axis];
        if (t >= t_limit) break;
        cell[axis] += step[axis];
        t_next[axis] += t_delta[axis];
        if (cell[axis] < 0 || cell[axis] >= v.dims[axis]) break;
    }
    return h;
}

public VoxelHit voxel_march(VoxelSceneConstants v, Texture3D<float4> albedo,
                            Texture3D<float4> normals, Texture3D<float4> positions,
                            float3 origin, float3 dir, float t_max) {
    return voxel_march_from(v, albedo, normals, positions, origin, dir, 0.0, t_max);
}
