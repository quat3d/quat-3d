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
//   * Laine, Karras, "Efficient Sparse Voxel Octrees", I3D 2010 (contours:
//     a voxel carries a bounding slab of the surface inside it, so the ray
//     meets the surface and not the cube. The per-voxel surface plane and
//     the axis-aligned surface box below are that idea for this dense grid).
//   * Sutherland, Hodgman, "Reentrant Polygon Clipping", CACM 1974
//     (triangle_bounds_in_box: the part of a triangle inside a voxel).
//
// CPU reference of the volume's placement: voxel_volume_for in
// engine/renderer/probe_grid.hpp; of its toroidal storage and the clip
// boxes a voxelisation rebuilds: engine/renderer/voxel_regions.hpp (R15.2).

import int_mod; // euclid_mod (toroidal storage)

// Boxes one voxelisation of a level rebuilds at most (k_max_voxel_clips):
// the slabs a scroll brought in (one per axis) and the region around what
// changed in the scene.
public static const int VOXEL_MAX_CLIPS = 4;

// One cascade level of the voxel scene (mirrors
// engine::renderer::GpuVoxelScene, std140, 208 bytes). Levels share the
// volume images, stacked along z (`dims.w` is this level's first z slice),
// and the accumulation buffer (they voxelise one after another). The
// images are addressed toroidally (voxel_texel): an absolute voxel keeps
// its texel while the volume scrolls.
public struct VoxelSceneConstants {
    public int4   base;  // xyz lattice voxel of the volume's minimum corner, w voxel count
    public int4   dims;  // xyz voxels per axis, w this level's z offset in the images
    public float4 voxel; // x voxel size m, y 1 / voxel size
    public float4 terrain_albedo; // rgb the terrain's mean diffuse albedo
    public int4   clips; // x the clip boxes this voxelisation rebuilds (0..VOXEL_MAX_CLIPS)
    // The boxes (inclusive, volume indices). A voxel in several belongs to
    // the first (voxel_clip_owner), so it is built once.
    public int4   clip_lo[VOXEL_MAX_CLIPS];
    public int4   clip_hi[VOXEL_MAX_CLIPS];
}

public static const int VOXEL_MAX_LEVELS = 3;

// The cascade (mirrors engine::renderer::GpuVoxelCascade, 640 bytes).
public struct VoxelCascadeConstants {
    public VoxelSceneConstants levels[VOXEL_MAX_LEVELS];
    public int4                info; // x levels
}

// Accumulation record per voxel (uints): albedo sums (x 255), coverage
// count, normal sums (x 127, signed), emission sums (x 64), surface
// position sums (offset in the voxel, 0..1, x 255), and two words of slice
// masks (the slices of the voxel its surfaces reach along x | y << 16, and
// along z: voxel_accumulate).
public static const uint VOXEL_ACCUM_STRIDE = 15;
public static const float VOXEL_POSITION_SCALE = 255.0;
// A voxel's surfaces form one plane only when their normals agree this well
// (the mean normal's length). Others (both sides of a thin slab, a box
// edge) hold the bounding box of their surfaces instead: VoxelBox.
public static const float VOXEL_PLANE_COHERENCE = 0.9;
// The surface box of a voxel is stored in slices of 1 / VOXEL_BOX_SLICES of
// the voxel per axis, rounded outward: it contains the voxel's surfaces and
// reaches at most one slice beyond them.
public static const int VOXEL_BOX_SLICES = 16;
// The positions volume's alpha: what its xyz hold for a solid voxel.
public static const float VOXEL_HOLDS_PLANE = 1.0;         // the mean surface point
public static const float VOXEL_HOLDS_BOX = 128.0 / 255.0; // the surface box (VoxelBox)
// How far (voxels) a point may lie in front of a voxel's stored plane and
// still count as on it: the bound on the error of dot(p - q, n) from storage.
// The plane point q is stored to 0.5 / VOXEL_POSITION_SCALE per axis, at most
// 0.5 / 255 x |n|_1 <= 0.87 / 255 along n. The normal is stored in steps of
// 1 / 127 with 0 exact (voxel_normal_encode), so an axis-aligned plane's
// normal has no error; a slanted one's is at most 0.5 / 127 per component,
// 0.5 / 127 x |p - q|_1 <= 3 / 255 for p anywhere in the voxel. Total
// ~3.9 / 255, rounded up to 4 / 255. This is ~1.6 % of a voxel: it switches
// off only probes that touch a surface and cannot hide a leak.
public static const float VOXEL_PLANE_EPSILON = 4.0 / 255.0;

// The normal volume's encoding (RGBA8_UNORM): n x 127 + 128 as a whole
// number of 255ths, so a 0 component is exactly 128 on every driver. With
// n x 0.5 + 0.5 it sat on the 127.5 rounding tie, which lavapipe and an
// NVIDIA L4 resolve differently: an axis-aligned plane tilted by 1 / 255 one
// way or the other, and a probe 2 / 255 of a voxel off it read as touching
// it on one driver and clear of it on the other (#389, #414).
public float3 voxel_normal_encode(float3 n) {
    return (round(clamp(n, -1.0, 1.0) * VOXEL_NORMAL_SCALE) + 128.0) / 255.0;
}

public float3 voxel_normal_decode(float3 stored) {
    return (round(stored * 255.0) - 128.0) / VOXEL_NORMAL_SCALE;
}
// Rounding slack (voxels) on a ray's parameters at a surface box's faces.
public static const float VOXEL_BOX_EPSILON = 1e-4;
// The positions volume's alpha above this: a plane (VOXEL_HOLDS_PLANE).
public static const float VOXEL_HOLDS_PLANE_ABOVE = 0.75;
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

// The bounds of the part of triangle (p0, p1, p2) inside the box [lo, hi]
// (Sutherland & Hodgman 1974: the triangle clipped against the six faces in
// turn). False when nothing of it is inside.
public bool triangle_bounds_in_box(float3 p0, float3 p1, float3 p2, float3 lo, float3 hi,
                                   out float3 bmin, out float3 bmax) {
    // A triangle clipped by six planes has at most nine vertices.
    float3 poly[10];
    float3 next[10];
    int n = 3;
    poly[0] = p0;
    poly[1] = p1;
    poly[2] = p2;
    bmin = lo;
    bmax = lo;
    for (int face = 0; face < 6 && n > 0; ++face) {
        int axis = face >> 1;
        float bound = (face & 1) == 0 ? lo[axis] : hi[axis];
        float sgn = (face & 1) == 0 ? 1.0 : -1.0;
        int m = 0;
        for (int i = 0; i < n; ++i) {
            float3 a = poly[i];
            float3 b = poly[i + 1 < n ? i + 1 : 0];
            float da = sgn * (a[axis] - bound);
            float db = sgn * (b[axis] - bound);
            if (da >= 0.0 && m < 10) next[m++] = a;
            if ((da >= 0.0) != (db >= 0.0) && m < 10) {
                float3 x = a + (b - a) * (da / (da - db));
                x[axis] = bound;
                next[m++] = x;
            }
        }
        n = m;
        for (int k = 0; k < n; ++k) poly[k] = next[k];
    }
    if (n == 0) return false;
    bmin = poly[0];
    bmax = poly[0];
    for (int j = 1; j < n; ++j) {
        bmin = min(bmin, poly[j]);
        bmax = max(bmax, poly[j]);
    }
    return true;
}

// The slices [lo, hi] (0..1 of the voxel along one axis) reach, as a mask.
uint voxel_slice_mask(float lo, float hi) {
    int last = VOXEL_BOX_SLICES - 1;
    int a = clamp(int(floor(lo * float(VOXEL_BOX_SLICES))), 0, last);
    int b = clamp(int(ceil(hi * float(VOXEL_BOX_SLICES))) - 1, a, last);
    return ((2u << uint(b)) - 1u) & ~((1u << uint(a)) - 1u);
}

// Adds one surface sample to voxel `p`'s accumulation record.
// `offset`: the surface point the sample stands for, in the voxel (0..1 per
// axis): the mean of them places the voxel's surface plane, so rays are not
// stopped by the part of a conservatively voxelised cell the surface does
// not reach. `box_lo` .. `box_hi`: the bounds of the surface in the voxel
// (0..1), whose union over the samples is the voxel's surface box.
public void voxel_accumulate(RWByteAddressBuffer accum, VoxelSceneConstants v, int3 p,
                             float3 albedo, float3 normal, float3 emission, float3 offset,
                             float3 box_lo, float3 box_hi) {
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
    accum.InterlockedOr(at + 52, voxel_slice_mask(box_lo.x, box_hi.x) |
                                     (voxel_slice_mask(box_lo.y, box_hi.y) << 16));
    accum.InterlockedOr(at + 56, voxel_slice_mask(box_lo.z, box_hi.z));
}

// The surface box of a voxel whose surfaces face several ways: the bounds of
// the geometry inside it, an axis-aligned take on the contours of Laine &
// Karras 2010. A ray hits such a voxel where it enters the box, so a 0.1 m
// slab in a 0.5 m voxel is 0.1 m thick (0.125 m: slices round outward) and a
// box's top edge is at the box's height. Concave contents (a floor meeting
// a wall) fill the box, as the whole voxel did before; the box never reaches
// beyond the voxel, so nothing leaks that the whole voxel stopped for a
// reason.
public struct VoxelBox {
    public float3 lo; // voxel units, in the volume
    public float3 hi;
}

// Packs slice ranges (first, last per axis) into the positions texel.
public float4 voxel_box_pack(uint3 first, uint3 last) {
    return float4(float3(first | (last << 4)) / 255.0, VOXEL_HOLDS_BOX);
}

public VoxelBox voxel_box_unpack(int3 cell, float4 stored) {
    uint3 b = uint3(stored.xyz * 255.0 + 0.5);
    VoxelBox box;
    box.lo = float3(cell) + float3(b & 15u) / float(VOXEL_BOX_SLICES);
    box.hi = float3(cell) + float3((b >> 4) + 1u) / float(VOXEL_BOX_SLICES);
    return box;
}

// The parameters (voxel units) at which the ray o + dir * t is inside
// `box`: x entry, y exit (entry > exit: it misses), and the axis of the
// face it enters through.
float2 voxel_box_span(VoxelBox box, float3 o, float3 inv, out int axis) {
    float3 a = (box.lo - o) * inv;
    float3 b = (box.hi - o) * inv;
    float3 tn = min(a, b);
    float3 tf = max(a, b);
    axis = tn.x >= tn.y ? (tn.x >= tn.z ? 0 : 2) : (tn.y >= tn.z ? 1 : 2);
    return float2(tn[axis], min(tf.x, min(tf.y, tf.z)));
}

// A ray's first solid voxel. `backface`: the ray started inside solid voxels
// (t is then the distance at which it leaves them) or entered a voxel whose
// surfaces face away from it.
public struct VoxelHit {
    public bool   hit;
    public bool   backface;
    public float  t;
    public int3   voxel;
    // The normal of the surface hit: the voxel's plane or the face of its
    // surface box, or the voxel face the ray entered through when it was
    // behind them already.
    public float3 face_normal;
    // How far (m) the hit lies behind the voxel's plane (a ray that was
    // behind it where it entered the voxel): `hit + face_normal * lift` is
    // on the surface.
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

// Texel of voxel `p` (volume index) of level `v` in the stacked volume
// images: its absolute lattice voxel wrapped into the dims (toroidal
// storage, voxel_storage on the CPU; euclid_mod, as a negative absolute
// voxel's % is not portable: #389), then the level's z offset.
public int3 voxel_texel(VoxelSceneConstants v, int3 p) {
    int3 t = euclid_mod(v.base.xyz + p, v.dims.xyz);
    return int3(t.x, t.y, t.z + v.dims.w);
}

// The first clip box holding volume index `p`, or -1 (voxel_clip_owner on
// the CPU).
public int voxel_clip_owner(VoxelSceneConstants v, int3 p) {
    for (int i = 0; i < min(v.clips.x, VOXEL_MAX_CLIPS); ++i) {
        if (all(p >= v.clip_lo[i].xyz) && all(p <= v.clip_hi[i].xyz)) return i;
    }
    return -1;
}

// The world-space corner of volume index `p`, computed from its absolute
// voxel, so a voxel rebuilt in a scroll slab gets the same corner, bit for
// bit, as when the whole volume is voxelised where it now stands.
public float3 voxel_corner(VoxelSceneConstants v, int3 p) {
    return float3(v.base.xyz + p) * v.voxel.x;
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
// surfaces facing several ways (both sides of a thin slab, a box edge) are
// hit where the ray enters their surface box (VoxelBox), for the same reason
// (#413).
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

    // Starting inside geometry: behind a solid voxel's plane, or in its
    // surface box.
    bool inside_solid = false;
    if (t_enter <= 0.0 && voxel_solid(v, albedo, cell)) {
        float4 stored = positions.Load(int4(voxel_texel(v, cell), 0));
        if (stored.a > VOXEL_HOLDS_PLANE_ABOVE) {
            float3 n = voxel_normal_decode(normals.Load(int4(voxel_texel(v, cell), 0)).xyz);
            float3 q = float3(cell) + stored.xyz;
            // A start within VOXEL_PLANE_EPSILON of the stored plane is on the
            // surface, where the sign of its distance is rounding noise (#389).
            // On the surface counts as inside, so such a probe is switched off
            // rather than seeing half the surface beneath it.
            inside_solid = dot(o - q, n) < length(n) * VOXEL_PLANE_EPSILON;
        } else {
            // The box's bounds are slice numbers, exact on every driver: on
            // its faces counts as inside too.
            VoxelBox box = voxel_box_unpack(cell, stored);
            inside_solid = all(o >= box.lo) && all(o <= box.hi);
        }
    }
    int max_steps = v.dims.x + v.dims.y + v.dims.z;
    for (int i = 0; i < max_steps; ++i) {
        bool solid = voxel_solid(v, albedo, cell);
        float t_out = min(t_next.x, min(t_next.y, t_next.z));
        // What a solid voxel holds: its plane's point or its surface box.
        float4 stored = float4(0.0, 0.0, 0.0, 0.0);
        if (solid) stored = positions.Load(int4(voxel_texel(v, cell), 0));
        bool plane = stored.a > VOXEL_HOLDS_PLANE_ABOVE;
        if (inside_solid) {
            // Left the geometry the ray started in: a back face, at the
            // first empty voxel or where the ray leaves a surface box (at
            // once, when the box does not reach where the ray enters its
            // voxel).
            float t_left = t;
            bool left = !solid;
            if (solid && !plane) {
                int box_axis;
                float2 span = voxel_box_span(voxel_box_unpack(cell, stored), o, inv, box_axis);
                bool in_box = span.x <= t + VOXEL_BOX_EPSILON && span.y >= t;
                left = !in_box || span.y < t_out - VOXEL_BOX_EPSILON;
                t_left = in_box ? max(span.y, t) : t;
            }
            if (left) {
                h.hit = true;
                h.backface = true;
                h.t = t_left * v.voxel.x;
                h.voxel = cell;
                return h;
            }
        } else if (solid) {
            if (plane) {
                float3 n =
                    normalize(voxel_normal_decode(normals.Load(int4(voxel_texel(v, cell), 0)).xyz));
                float3 q = float3(cell) + stored.xyz;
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
                    // Behind the plane at entry, on the side its normal
                    // points away from: that far behind the surface. (From
                    // the other side the entry is already off it.)
                    h.lift = (!crosses && denom < 0.0) ? max(-s_in, 0.0) * v.voxel.x : 0.0;
                    return h;
                }
                // The ray passes this voxel without crossing its surface.
            } else {
                int box_axis;
                float2 span = voxel_box_span(voxel_box_unpack(cell, stored), o, inv, box_axis);
                if (span.x <= span.y && span.y >= t) {
                    // Entering the box inside the voxel: its face there.
                    // Already in it where the ray enters the voxel: the
                    // voxel's face, as for a voxel solid throughout.
                    bool at_box = span.x > t;
                    int face = at_box ? box_axis : axis;
                    h.hit = true;
                    h.t = max(span.x, t) * v.voxel.x;
                    h.voxel = cell;
                    float3 fn = float3(0.0, 0.0, 0.0);
                    fn[face] = -float(step[face]);
                    h.face_normal = fn;
                    return h;
                }
                // The ray passes this voxel beside its surfaces.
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
