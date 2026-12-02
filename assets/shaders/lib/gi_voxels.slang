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
//   * Crassin, Neyret, Sainz, Green, Eisemann, "Interactive Indirect
//     Illumination Using Voxel Cone Tracing", Pacific Graphics 2011
//     (anisotropic voxels: per-direction voxel values, so a voxel holding
//     surfaces that face several ways shows each ray the ones facing it;
//     the direction bins below).
//   * Cyrus, Beck, "Generalized Two- and Three-Dimensional Clipping",
//     Computers & Graphics 3(1), 1978 (clipping the ray against the bins'
//     half-spaces).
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
// position sums (offset in the voxel, 0..1, x 255), then per direction bin
// (+x, -x, +y, -y, +z, -z: the sign and dominant axis of a sample's normal)
// its sample count and the sum of its position along that axis (x 255).
public static const uint VOXEL_ACCUM_STRIDE = 25;
public static const uint VOXEL_ACCUM_BINS = 13; // first uint of the bins
public static const int  VOXEL_BINS = 6;
public static const float VOXEL_POSITION_SCALE = 255.0;
// A voxel's surfaces form one plane only when their normals agree this well
// (the mean normal's length); others (both sides of a thin wall, a box
// edge) are hit at the planes of their direction bins (VoxelPlanes).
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
// `plane_normal`: the surface's geometric normal, which picks its direction
// bin; a double-sided surface (`normal` zero: it has no back) goes into the
// bins of both its sides.
public void voxel_accumulate(RWByteAddressBuffer accum, VoxelSceneConstants v, int3 p,
                             float3 albedo, float3 normal, float3 emission, float3 offset,
                             float3 plane_normal) {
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
    if (any(plane_normal != 0.0)) {
        int axis = voxel_dominant_axis(plane_normal);
        bool positive = plane_normal[axis] >= 0.0;
        bool two_sided = all(normal == 0.0);
        for (int side = 0; side < 2; ++side) {
            if (side == 1 && !two_sided) break;
            int bin = axis * 2 + ((positive != (side == 1)) ? 0 : 1);
            uint b = at + (VOXEL_ACCUM_BINS + uint(bin) * 2) * 4;
            accum.InterlockedAdd(b, 1u);
            accum.InterlockedAdd(b + 4, q[axis]);
        }
    }
}

// Dominant axis of a direction (0 x, 1 y, 2 z).
public int voxel_dominant_axis(float3 n) {
    float3 an = abs(n);
    return an.x >= an.y ? (an.x >= an.z ? 0 : 2) : (an.y >= an.z ? 1 : 2);
}

// The direction bins' planes of one voxel: per bin (+x, -x, +y, -y, +z, -z)
// the mean offset of its surfaces along the bin's axis (voxel units, 0..1)
// or -1 when the bin is empty. Stored as two RGBA8 texels per voxel
// (voxel_planes_texel): 0 empty, else 1 + 254 x offset.
public struct VoxelPlanes {
    public float offset[6];

    public bool present(int bin) { return offset[bin] >= 0.0; }
    // The bin's outward normal.
    public float3 normal(int bin) {
        float3 n = float3(0.0, 0.0, 0.0);
        n[bin / 2] = (bin & 1) == 0 ? 1.0 : -1.0;
        return n;
    }
    // Signed distance (voxels) of `p` (voxel-local, 0..1) in front of bin's plane.
    public float distance(int bin, float3 p) {
        float s = (bin & 1) == 0 ? 1.0 : -1.0;
        return s * (p[bin / 2] - offset[bin]);
    }
}

public float4 voxel_planes_encode(float o0, float o1, float o2, float o3) {
    float4 o = float4(o0, o1, o2, o3);
    return float4(o.x < 0.0 ? 0.0 : (1.0 + 254.0 * saturate(o.x)) / 255.0,
                  o.y < 0.0 ? 0.0 : (1.0 + 254.0 * saturate(o.y)) / 255.0,
                  o.z < 0.0 ? 0.0 : (1.0 + 254.0 * saturate(o.z)) / 255.0,
                  o.w < 0.0 ? 0.0 : (1.0 + 254.0 * saturate(o.w)) / 255.0);
}

float voxel_planes_decode1(float e) {
    float b = round(e * 255.0);
    return b < 0.5 ? -1.0 : (b - 1.0) / 254.0;
}

// Texel `k` (0: +x -x +y -y, 1: +z -z) of voxel `p`'s planes.
public int3 voxel_planes_texel(VoxelSceneConstants v, int3 p, int k) {
    return int3(p.x * 2 + k, p.y, p.z + v.dims.w);
}

public VoxelPlanes voxel_load_planes(VoxelSceneConstants v, Texture3D<float4> planes, int3 p) {
    float4 a = planes.Load(int4(voxel_planes_texel(v, p, 0), 0));
    float4 b = planes.Load(int4(voxel_planes_texel(v, p, 1), 0));
    VoxelPlanes vp;
    vp.offset[0] = voxel_planes_decode1(a.x);
    vp.offset[1] = voxel_planes_decode1(a.y);
    vp.offset[2] = voxel_planes_decode1(a.z);
    vp.offset[3] = voxel_planes_decode1(a.w);
    vp.offset[4] = voxel_planes_decode1(b.x);
    vp.offset[5] = voxel_planes_decode1(b.y);
    return vp;
}

// Whether the solid of a voxel whose surfaces face several ways is the
// intersection of its bins' half-spaces (a box edge or corner, a thin slab:
// the surfaces' mean point lies behind every plane) or their union (a
// concave corner, e.g. floor meeting wall: the mean point is in front).
public bool voxel_planes_convex(VoxelPlanes vp, float3 mean) {
    for (int b = 0; b < VOXEL_BINS; ++b) {
        if (vp.present(b) && vp.distance(b, mean) > VOXEL_PLANE_EPSILON) return false;
    }
    return true;
}

// Whether voxel-local point `p` lies in the solid the bins bound (on a
// plane counts as inside, as for the single plane: VOXEL_PLANE_EPSILON).
public bool voxel_planes_inside(VoxelPlanes vp, bool convex, float3 p) {
    bool any_present = false;
    for (int b = 0; b < VOXEL_BINS; ++b) {
        if (!vp.present(b)) continue;
        any_present = true;
        bool behind = vp.distance(b, p) < VOXEL_PLANE_EPSILON;
        if (convex && !behind) return false;
        if (!convex && behind) return true;
    }
    return convex ? any_present : !any_present;
}

// Where a ray (voxel units: origin `o`, unit `dir`, inside the voxel `cell`
// for t in [t_in, t_out]) enters the solid the bins bound. Cyrus-Beck: each
// plane the ray meets head-on (a facing bin) starts its half-space at the
// crossing, each one it leaves through ends it there; the convex solid is
// their intersection, the concave one their union. `hit_bin` receives the
// plane entered (-1: the voxel's entry face). Returns t, or t_out + 1 for
// a miss.
public float voxel_planes_enter(VoxelPlanes vp, bool convex, int3 cell, float3 o, float3 dir,
                                float t_in, float t_out, out int hit_bin) {
    hit_bin = -1;
    float lo = t_in;
    float hi = t_out;
    float best = t_out + 1.0;
    for (int b = 0; b < VOXEL_BINS; ++b) {
        if (!vp.present(b)) continue;
        int a = b / 2;
        float s = (b & 1) == 0 ? 1.0 : -1.0;
        float plane = float(cell[a]) + vp.offset[b];
        float d = s * dir[a]; // > 0: leaving the half-space behind the plane
        float in_front = s * (o[a] + dir[a] * t_in - plane);
        float t_cross = abs(dir[a]) > 1e-8 ? (plane - o[a]) / dir[a] : 1e30;
        // The part of [t_in, t_out] behind this plane.
        float b_lo = t_in;
        float b_hi = t_out;
        if (d < 0.0) {
            b_lo = max(t_in, t_cross);
        } else if (d > 0.0) {
            b_hi = min(t_out, t_cross);
        } else if (in_front > 0.0) {
            b_lo = t_out + 1.0; // parallel, in front: never behind
        }
        if (convex) {
            if (b_lo > lo) {
                lo = b_lo;
                hit_bin = d < 0.0 ? b : hit_bin;
            }
            hi = min(hi, b_hi);
        } else if (b_lo <= b_hi && b_lo < best) {
            best = b_lo;
            hit_bin = (d < 0.0 && b_lo > t_in) ? b : -1;
        }
    }
    if (convex) return lo <= hi ? lo : t_out + 1.0;
    return best;
}

// A ray's first solid voxel. `backface`: the ray started inside solid voxels
// (t is then the distance at which it leaves them) or entered a voxel whose
// surfaces face away from it.
public struct VoxelHit {
    public bool   hit;
    public bool   backface;
    public float  t;
    public int3   voxel;
    // The surface's normal facing the ray: its plane's, or the voxel face
    // the ray entered through where the voxel holds no plane for it.
    public float3 face_normal;
    // How far (voxels) the hit point lies behind its surface: a ray already
    // behind a plane where it enters the voxel is hit at the entry.
    // Anything leaving the surface (shadow rays) starts this far out first.
    public float  lift;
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
// surfaces facing several ways (both sides of a thin wall, a box edge) are
// hit at the planes of their direction bins (VoxelPlanes).
// `t_min` (m) starts the march further along the ray (a ray continuing
// in a coarser level from where it left a finer one); such a ray never
// counts as starting inside geometry.
public VoxelHit voxel_march_from(VoxelSceneConstants v, Texture3D<float4> albedo,
                                 Texture3D<float4> normals, Texture3D<float4> positions,
                                 Texture3D<float4> planes, float3 origin, float3 dir,
                                 float t_min, float t_max) {
    VoxelHit h;
    h.hit = false;
    h.backface = false;
    h.t = t_max;
    h.voxel = int3(0, 0, 0);
    h.face_normal = -dir;
    h.lift = 0.0;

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
        float3 mean = positions.Load(int4(voxel_texel(v, cell), 0)).xyz;
        float3 q = float3(cell) + mean;
        // A start within VOXEL_PLANE_EPSILON of the stored plane is on the
        // surface, where the sign of its distance is rounding noise (#389).
        // On the surface counts as inside, so such a probe is switched off
        // rather than seeing half the surface beneath it.
        if (coherence > VOXEL_PLANE_COHERENCE) {
            inside_solid = dot(o - q, n) < coherence * VOXEL_PLANE_EPSILON;
        } else {
            // Surfaces facing several ways: inside the solid their direction
            // bins bound (a voxel without bins counts as solid throughout).
            VoxelPlanes vp = voxel_load_planes(v, planes, cell);
            inside_solid = voxel_planes_inside(vp, voxel_planes_convex(vp, mean), o - float3(cell));
        }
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
                    h.lift = crosses ? 0.0 : max(-s_in, 0.0);
                    return h;
                }
                // The ray passes this voxel without crossing its surface.
            } else {
                // Surfaces facing several ways (both sides of a thin slab, a
                // box edge, a floor meeting a wall): the ray meets the planes
                // of the direction bins facing it (Crassin et al. 2011's
                // anisotropic voxels), clipped against their half-spaces.
                // Taking the whole voxel as solid instead put such surfaces
                // on the voxel's boundary, up to a voxel off: gi-room's
                // 0.1 m floor stood 0.4 m high and its pillar top reached
                // into the skylight's sunbeam (#413).
                float3 fn = float3(0.0, 0.0, 0.0);
                fn[axis] = -float(step[axis]);
                VoxelPlanes vp = voxel_load_planes(v, planes, cell);
                float3 mean = positions.Load(int4(voxel_texel(v, cell), 0)).xyz;
                bool any_bin = false;
                bool facing = false;
                for (int b = 0; b < VOXEL_BINS; ++b) {
                    if (!vp.present(b)) continue;
                    any_bin = true;
                    if (dot(vp.normal(b), dir) < 0.0) facing = true;
                }
                if (!any_bin) {
                    h.hit = true;
                    h.t = t * v.voxel.x;
                    h.voxel = cell;
                    h.face_normal = fn;
                    return h;
                }
                int bin;
                float th = voxel_planes_enter(vp, voxel_planes_convex(vp, mean), cell, o, dir, t,
                                              t_out, bin);
                if (th <= t_out) {
                    h.hit = true;
                    h.t = th * v.voxel.x;
                    h.voxel = cell;
                    h.face_normal = bin >= 0 ? vp.normal(bin) : fn;
                    // Only surfaces facing away: the ray reaches them from
                    // behind.
                    h.backface = !facing;
                    return h;
                }
                // The ray passes the voxel outside its surfaces.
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
                            Texture3D<float4> planes, float3 origin, float3 dir, float t_max) {
    return voxel_march_from(v, albedo, normals, positions, planes, origin, dir, 0.0, t_max);
}
