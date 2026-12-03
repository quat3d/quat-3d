// gi_voxelize.slang — voxelises one instanced mesh draw into the tier-0 GI
// voxel scene's accumulation buffer (R15.1, VoxelScene in voxel_scene.cpp).
//
// One workgroup per 64 triangles of one instance. Each triangle is
// transformed to world space; its work is the voxel columns of its
// projection onto the plane facing its dominant normal axis. The group
// takes a prefix sum of its triangles' column counts in shared memory and
// its 64 threads share the union of the columns (each finds its triangle by
// binary search), so a floor triangle spanning thousands of columns spreads
// over the whole group instead of stalling one thread (workgroup-level work
// distribution, as GPU software rasterisers balance large triangles). In
// each column only the voxels the triangle's plane passes through are
// tested against Schwarz & Seidel's conservative triangle / box overlap
// (lib/gi_voxels.slang). Each
// overlapped voxel gets the surface's diffuse albedo there (base colour
// factor x texture at the voxel centre's projection, from a mip whose texel
// matches the voxel's footprint), its normal and emission, added with
// integer atomics so the mean does not depend on the order (Crassin & Green
// 2012). Alpha-masked surfaces are skipped where cut out.
//
// R15.2: only the voxels in the level's clip boxes are built (the slabs a
// scroll brought in, the region around what changed); a triangle's columns
// span the part of its bounds those boxes cover, and a voxel in that span
// but in no box is skipped. Voxel corners and column ranges are computed
// from absolute lattice voxels, so a voxel built in a scroll slab is bit
// for bit the voxel a whole-volume voxelisation at the new place builds.

import gi_voxels;
import instancing;
import material;

// Base-colour textures of one voxelisation's draws (VoxelScene binds up to
// this many; a draw past them uses its base colour factor alone).
static const uint GI_VOXEL_TEXTURES = 64;
static const uint GI_NO_TEXTURE = 0xffffffffu;

// asset::Vertex (48 bytes: position, normal, uv, tangent) as scalars: a
// float3 at offset 12 would straddle a 16-byte boundary, which buffer
// pointers' layout rules forbid (spirv-val).
struct GiVertex {
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
    float tx, ty, tz, tw;

    float3 position() { return float3(px, py, pz); }
    float2 uv() { return float2(u, v); }
}

// One index (a struct, not a bare uint pointer: older SPIRV-Cross releases
// size a pointer-to-scalar like the scalar; lib/instancing.slang).
struct GiIndex {
    uint value;
}

// Mirrors VoxelizePush in voxel_scene.cpp (80 bytes).
struct VoxelizePush {
    GiVertex*          vertices;
    GiIndex*           indices;
    InstanceData*      instances; // this draw's first instance
    PbrMaterialParams* material;
    uint               first_index;
    uint               triangle_count;
    uint               texture; // index into g_textures, GI_NO_TEXTURE: none
    uint               level; // the voxel cascade level this dispatch fills
    float4             bounds_lo; // xyz the mesh's object-space bounds, w 1 = cull instances by them
    float4             bounds_hi; // xyz
}
[[vk::push_constant]] VoxelizePush pc;

ConstantBuffer<VoxelCascadeConstants> g_voxels;
RWByteAddressBuffer                 g_accum;
Texture2D                           g_textures[GI_VOXEL_TEXTURES];
SamplerState                        g_sampler;

// Albedo of the surface at `uv`: base colour x texture (mip `lod`), with the
// alpha the mask test reads.
float4 surface_color(PbrMaterialParams m, float2 uv, float lod) {
    float4 c = m.base_color_factor;
    if (pc.texture != GI_NO_TEXTURE && (m.flags & MATERIAL_HAS_BASE_COLOR) != 0) {
        float2 tuv = material_transform_uv(m, 0, uv);
        c *= g_textures[pc.texture].SampleLevel(g_sampler, tuv, lod);
    }
    return c;
}

// Faces and edges lying exactly on voxel boundaries (lattice-aligned
// geometry): the closed-box overlap test gave them the voxels on both sides,
// so every aligned edge of an opening grew into it by a voxel (gi-room's
// skylight lost a third of its area at 0.5 m voxels, #413). The test box
// shrinks by this fraction of a voxel on every side, so a mere touch along
// a boundary (zero area) no longer counts, and triangles move twice it
// against their normal (compute_main), so a face coplanar with a voxel face
// lands in the voxel behind it alone. Faces through a voxel's interior keep
// it: the effect is 1/1000 of a voxel.
static const float VOXEL_BOUNDARY_EPS = 1e-3;

static const uint GROUP = 64;

// The group's triangles (world space) and their column ranges.
groupshared float3 gs_p[GROUP * 3];
groupshared float2 gs_uv[GROUP * 3];
groupshared int3   gs_lo[GROUP];
groupshared int3   gs_hi[GROUP];
groupshared float  gs_lod[GROUP];
groupshared uint   gs_prefix[GROUP]; // inclusive prefix sum of column counts

int dominant_axis(float3 n) {
    float3 an = abs(n);
    return an.x >= an.y ? (an.x >= an.z ? 0 : 2) : (an.y >= an.z ? 1 : 2);
}

// Voxelises column `col` (u, w indices along the triangle's projection
// axes) of triangle `t` of the group.
void voxelize_column(VoxelSceneConstants v, PbrMaterialParams m, uint t, uint local) {
    float3 p0 = gs_p[t * 3 + 0];
    float3 p1 = gs_p[t * 3 + 1];
    float3 p2 = gs_p[t * 3 + 2];
    float3 n = normalize(cross(p1 - p0, p2 - p0));
    int d = dominant_axis(n);
    int u = (d + 1) % 3;
    int w = (d + 2) % 3;
    int3 vmin = gs_lo[t];
    int3 vmax = gs_hi[t];
    int width = vmax[u] - vmin[u] + 1;
    int cu = vmin[u] + int(local) % width;
    int cw = vmin[w] + int(local) / width;

    float vs = v.voxel.x;
    int3 base = v.base.xyz;
    float plane = dot(n, p0);
    float zlo = 1e30;
    float zhi = -1e30;
    for (int k = 0; k < 4; ++k) {
        float xu = float(base[u] + cu + (k & 1)) * vs;
        float xw = float(base[w] + cw + (k >> 1)) * vs;
        float z = (plane - n[u] * xu - n[w] * xw) / n[d];
        zlo = min(zlo, z);
        zhi = max(zhi, z);
    }
    // Clamped in float (one voxel beyond the range) before the int
    // conversion, as compute_main's bounds.
    float fdlo = clamp(floor(zlo * v.voxel.y) - float(base[d]), float(vmin[d]) - 1.0,
                       float(vmax[d]) + 1.0);
    float fdhi = clamp(floor(zhi * v.voxel.y) - float(base[d]), float(vmin[d]) - 1.0,
                       float(vmax[d]) + 1.0);
    int dlo = max(vmin[d], int(fdlo));
    int dhi = min(vmax[d], int(fdhi));
    if (dlo > dhi) return;

    TriangleBoxTest test;
    // Shrunk by VOXEL_BOUNDARY_EPS on every side (boundary contacts).
    float eps = VOXEL_BOUNDARY_EPS * vs;
    test.setup(p0, p1, p2, float3(vs - 2.0 * eps, vs - 2.0 * eps, vs - 2.0 * eps));
    float3 e0 = p1 - p0;
    float3 e1 = p2 - p0;
    float d00 = dot(e0, e0);
    float d01 = dot(e0, e1);
    float d11 = dot(e1, e1);
    float denom = d00 * d11 - d01 * d01;
    bool masked = (m.flags & MATERIAL_ALPHA_MASK) != 0;
    // Double-sided surfaces have no back: they store no normal, so rays
    // reaching them from either side shade them by the face they entered.
    bool two_sided = (m.flags & MATERIAL_DOUBLE_SIDED) != 0;
    float diffuse = 1.0 - saturate(m.metallic_factor);
    for (int cd = dlo; cd <= dhi; ++cd) {
        int3 cell;
        cell[u] = cu;
        cell[w] = cw;
        cell[d] = cd;
        if (voxel_clip_owner(v, cell) < 0) continue; // between the clip boxes
        float3 corner = voxel_corner(v, cell);
        if (!test.overlaps(corner + eps)) continue;
        // The voxel centre projected onto the triangle (clamped).
        float3 q = corner + 0.5 * vs - p0;
        float d20 = dot(q, e0);
        float d21 = dot(q, e1);
        float bv = saturate((d11 * d20 - d01 * d21) / denom);
        float bw = saturate((d00 * d21 - d01 * d20) / denom);
        float sum = bv + bw;
        if (sum > 1.0) {
            bv /= sum;
            bw /= sum;
        }
        float2 uv = gs_uv[t * 3 + 0] * (1.0 - bv - bw) + gs_uv[t * 3 + 1] * bv +
                    gs_uv[t * 3 + 2] * bw;
        float4 col = surface_color(m, uv, gs_lod[t]);
        if (masked && col.a < m.alpha_cutoff) continue;
        // The surface point standing for this voxel: the projection of its
        // centre onto the triangle (barycentrics clamped above).
        float3 surface = p0 + e0 * bv + e1 * bw;
        float3 offset = (surface - corner) * v.voxel.y;
        // The part of the triangle in this voxel bounds its surface box
        // (the sample point alone when the conservative test let through a
        // triangle that only touches the voxel).
        float3 bmin;
        float3 bmax;
        float3 box_lo = offset;
        float3 box_hi = offset;
        if (triangle_bounds_in_box(p0, p1, p2, corner, corner + vs, bmin, bmax)) {
            box_lo = (bmin - corner) * v.voxel.y;
            box_hi = (bmax - corner) * v.voxel.y;
        }
        voxel_accumulate(g_accum, v, cell, col.rgb * diffuse,
                         two_sided ? float3(0.0, 0.0, 0.0) : n, m.emissive_factor.xyz, offset,
                         saturate(box_lo), saturate(box_hi));
    }
}

// True when instance `inst`'s world bounds (the mesh's object-space bounds,
// transformed) reach a clip box: one test per workgroup skips every
// triangle of an instance outside the rebuilt voxels (a scroll slab or a
// moved object rebuilds a sliver of the volume; the other instances of a
// batch that reaches into it bring nothing).
bool instance_in_clips(VoxelSceneConstants v, InstanceData inst) {
    float3 bmin = float3(1e30, 1e30, 1e30);
    float3 bmax = float3(-1e30, -1e30, -1e30);
    for (int k = 0; k < 8; ++k) {
        float3 c = float3((k & 1) != 0 ? pc.bounds_hi.x : pc.bounds_lo.x,
                          (k & 2) != 0 ? pc.bounds_hi.y : pc.bounds_lo.y,
                          (k & 4) != 0 ? pc.bounds_hi.z : pc.bounds_lo.z);
        float3 p = inst.world_position(c).xyz;
        bmin = min(bmin, p);
        bmax = max(bmax, p);
    }
    // One voxel of margin, as the CPU's batch regions (conservative
    // voxelisation reaches into it), clamped in float before the int
    // conversion.
    float3 fdims = float3(v.dims.xyz);
    float3 fbase = float3(v.base.xyz);
    int3 a = int3(clamp(floor(bmin * v.voxel.y) - fbase - 1.0, -1.0, fdims));
    int3 b = int3(clamp(floor(bmax * v.voxel.y) - fbase + 1.0, -1.0, fdims));
    for (int i = 0; i < min(v.clips.x, VOXEL_MAX_CLIPS); ++i) {
        if (all(max(a, v.clip_lo[i].xyz) <= min(b, v.clip_hi[i].xyz))) return true;
    }
    return false;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID) {
    VoxelSceneConstants v = g_voxels.levels[pc.level];
    // Uniform over the group, so the early return precedes every barrier.
    if (pc.bounds_lo.w > 0.5 && !instance_in_clips(v, pc.instances[group.y])) return;
    uint lane = thread.x;
    uint tri = group.x * GROUP + lane;
    uint columns = 0;
    if (tri < pc.triangle_count) {
        InstanceData inst = pc.instances[group.y];
        GiVertex a = pc.vertices[pc.indices[pc.first_index + tri * 3 + 0].value];
        GiVertex b = pc.vertices[pc.indices[pc.first_index + tri * 3 + 1].value];
        GiVertex c = pc.vertices[pc.indices[pc.first_index + tri * 3 + 2].value];
        float3 p0 = inst.world_position(a.position()).xyz;
        float3 p1 = inst.world_position(b.position()).xyz;
        float3 p2 = inst.world_position(c.position()).xyz;
        float3 nn = cross(p1 - p0, p2 - p0);
        float area2 = length(nn);
        // Faces on voxel boundaries: see VOXEL_BOUNDARY_EPS. A surface bounds
        // the solid behind it, so it moves 2 eps against its normal: a face
        // coplanar with a voxel face then lies inside the voxel behind it,
        // which the shrunk test box still sees.
        if (area2 > 1e-12) {
            float3 nudge = nn * (2.0 * VOXEL_BOUNDARY_EPS * v.voxel.x / area2);
            p0 -= nudge;
            p1 -= nudge;
            p2 -= nudge;
        }
        // The triangle's voxels (volume indices, from absolute ones),
        // clamped in float first (one voxel beyond each side) so a far
        // triangle's coordinates never overflow the int conversion
        // (undefined); then the part of them the clip boxes cover.
        float3 fdims = float3(v.dims.xyz);
        float3 fbase = float3(v.base.xyz);
        float3 fmin = clamp(floor(min(p0, min(p1, p2)) * v.voxel.y) - fbase, -1.0, fdims);
        float3 fmax = clamp(floor(max(p0, max(p1, p2)) * v.voxel.y) - fbase, -1.0, fdims);
        int3 tmin = int3(fmin);
        int3 tmax = int3(fmax);
        int3 vmin = int3(0x7fffffff, 0x7fffffff, 0x7fffffff);
        int3 vmax = int3(-0x7fffffff, -0x7fffffff, -0x7fffffff);
        for (int i = 0; i < min(v.clips.x, VOXEL_MAX_CLIPS); ++i) {
            int3 a = max(tmin, v.clip_lo[i].xyz);
            int3 b = min(tmax, v.clip_hi[i].xyz);
            if (all(a <= b)) {
                vmin = min(vmin, a);
                vmax = max(vmax, b);
            }
        }
        // Degenerate (or non-finite) triangles and ones outside the volume
        // bring no columns.
        if (area2 > 1e-12 && all(vmin <= vmax)) {
            int d = dominant_axis(nn / area2);
            int u = (d + 1) % 3;
            int w = (d + 2) % 3;
            columns = uint((vmax[u] - vmin[u] + 1) * (vmax[w] - vmin[w] + 1));
            gs_p[lane * 3 + 0] = p0;
            gs_p[lane * 3 + 1] = p1;
            gs_p[lane * 3 + 2] = p2;
            gs_uv[lane * 3 + 0] = a.uv();
            gs_uv[lane * 3 + 1] = b.uv();
            gs_uv[lane * 3 + 2] = c.uv();
            gs_lo[lane] = vmin;
            gs_hi[lane] = vmax;
            // Texture LOD: the texels one voxel spans (uv area per world area).
            float lod = 0.0;
            if (pc.texture != GI_NO_TEXTURE) {
                float2 duv1 = b.uv() - a.uv();
                float2 duv2 = c.uv() - a.uv();
                float uv_area2 = abs(duv1.x * duv2.y - duv1.y * duv2.x);
                uint tw;
                uint th;
                g_textures[pc.texture].GetDimensions(tw, th);
                float uv_per_m = sqrt(uv_area2 / area2);
                lod = max(0.0, log2(max(uv_per_m * v.voxel.x * float(max(tw, th)), 1e-6)));
            }
            gs_lod[lane] = lod;
        }
    }
    // Inclusive prefix sum of the column counts (Hillis-Steele).
    gs_prefix[lane] = columns;
    GroupMemoryBarrierWithGroupSync();
    for (uint offset = 1; offset < GROUP; offset <<= 1) {
        uint add = lane >= offset ? gs_prefix[lane - offset] : 0;
        GroupMemoryBarrierWithGroupSync();
        gs_prefix[lane] += add;
        GroupMemoryBarrierWithGroupSync();
    }
    uint total = gs_prefix[GROUP - 1];
    if (total == 0) return;
    PbrMaterialParams m = *pc.material;
    for (uint col = lane; col < total; col += GROUP) {
        // The triangle owning column `col`: the first prefix above it.
        uint lo_t = 0;
        uint hi_t = GROUP - 1;
        while (lo_t < hi_t) {
            uint mid = (lo_t + hi_t) / 2;
            if (gs_prefix[mid] > col) hi_t = mid; else lo_t = mid + 1;
        }
        uint start = lo_t > 0 ? gs_prefix[lo_t - 1] : 0;
        voxelize_column(v, m, lo_t, col - start);
    }
}
