// gi_voxelize.slang — voxelises one instanced mesh draw into the tier-0 GI
// voxel scene's accumulation buffer (R15.1, VoxelScene in voxel_scene.cpp).
//
// One thread per (triangle, instance). The triangle is transformed to world
// space and walked over the voxel columns of its projection onto the plane
// facing its dominant normal axis; in each column only the voxels the
// triangle's plane passes through are tested against Schwarz & Seidel's
// conservative triangle / box overlap (lib/gi_voxels.slang). Each
// overlapped voxel gets the surface's diffuse albedo there (base colour
// factor x texture at the voxel centre's projection, from a mip whose texel
// matches the voxel's footprint), its normal and emission, added with
// integer atomics so the mean does not depend on the order (Crassin & Green
// 2012). Alpha-masked surfaces are skipped where cut out.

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

// Mirrors VoxelizePush in voxel_scene.cpp (48 bytes).
struct VoxelizePush {
    GiVertex*          vertices;
    GiIndex*           indices;
    InstanceData*      instances; // this draw's first instance
    PbrMaterialParams* material;
    uint               first_index;
    uint               triangle_count;
    uint               texture; // index into g_textures, GI_NO_TEXTURE: none
    uint               pad;
}
[[vk::push_constant]] VoxelizePush pc;

ConstantBuffer<VoxelSceneConstants> g_voxels;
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

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint tri = tid.x;
    if (tri >= pc.triangle_count) return;
    InstanceData inst = pc.instances[tid.y];
    uint i0 = pc.indices[pc.first_index + tri * 3 + 0].value;
    uint i1 = pc.indices[pc.first_index + tri * 3 + 1].value;
    uint i2 = pc.indices[pc.first_index + tri * 3 + 2].value;
    GiVertex a = pc.vertices[i0];
    GiVertex b = pc.vertices[i1];
    GiVertex c = pc.vertices[i2];
    float3 p0 = inst.world_position(a.position()).xyz;
    float3 p1 = inst.world_position(b.position()).xyz;
    float3 p2 = inst.world_position(c.position()).xyz;
    float3 n = cross(p1 - p0, p2 - p0);
    float area2 = length(n);
    if (!(area2 > 1e-12)) return; // degenerate (or non-finite)
    n /= area2;

    VoxelSceneConstants v = g_voxels;
    float vs = v.voxel.x;
    float3 lo = voxel_min_corner(v);
    // Triangle bounds in voxels, clipped to the volume.
    float3 bmin = (min(p0, min(p1, p2)) - lo) * v.voxel.y;
    float3 bmax = (max(p0, max(p1, p2)) - lo) * v.voxel.y;
    int3 vmin = max(int3(floor(bmin)), int3(0, 0, 0));
    int3 vmax = min(int3(floor(bmax)), v.dims.xyz - 1);
    if (any(vmin > vmax)) return;

    PbrMaterialParams m = *pc.material;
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
        lod = max(0.0, log2(max(uv_per_m * vs * float(max(tw, th)), 1e-6)));
    }
    bool masked = (m.flags & MATERIAL_ALPHA_MASK) != 0;
    // Double-sided surfaces have no back: they store no normal, so rays
    // reaching them from either side shade them by the face they entered.
    bool two_sided = (m.flags & MATERIAL_DOUBLE_SIDED) != 0;
    float3 emission = m.emissive_factor.xyz;
    float diffuse = 1.0 - saturate(m.metallic_factor);

    TriangleBoxTest test;
    test.setup(p0, p1, p2, float3(vs, vs, vs));

    // Walk the columns along the dominant axis `d` (u, v the other two).
    float3 an = abs(n);
    int d = an.x >= an.y ? (an.x >= an.z ? 0 : 2) : (an.y >= an.z ? 1 : 2);
    int u = (d + 1) % 3;
    int w = (d + 2) % 3;
    float plane = dot(n, p0);
    // Barycentric setup for the voxel centres' projections onto the triangle.
    float3 e0 = p1 - p0;
    float3 e1 = p2 - p0;
    float d00 = dot(e0, e0);
    float d01 = dot(e0, e1);
    float d11 = dot(e1, e1);
    float denom = d00 * d11 - d01 * d01;
    if (!(abs(denom) > 1e-20)) return;

    for (int cu = vmin[u]; cu <= vmax[u]; ++cu) {
        for (int cw = vmin[w]; cw <= vmax[w]; ++cw) {
            // The plane's extent along d over this column's footprint.
            float zlo = 1e30;
            float zhi = -1e30;
            for (int k = 0; k < 4; ++k) {
                float xu = lo[u] + float(cu + (k & 1)) * vs;
                float xw = lo[w] + float(cw + (k >> 1)) * vs;
                float z = (plane - n[u] * xu - n[w] * xw) / n[d];
                zlo = min(zlo, z);
                zhi = max(zhi, z);
            }
            int dlo = max(vmin[d], int(floor((zlo - lo[d]) * v.voxel.y)));
            int dhi = min(vmax[d], int(floor((zhi - lo[d]) * v.voxel.y)));
            for (int cd = dlo; cd <= dhi; ++cd) {
                int3 cell;
                cell[u] = cu;
                cell[w] = cw;
                cell[d] = cd;
                float3 corner = lo + float3(cell) * vs;
                if (!test.overlaps(corner)) continue;
                // The voxel centre projected onto the triangle (clamped).
                float3 q = corner + 0.5 * vs - p0;
                float d20 = dot(q, e0);
                float d21 = dot(q, e1);
                float bv = saturate((d11 * d20 - d01 * d21) / denom);
                float bw = saturate((d00 * d21 - d01 * d20) / denom);
                float s = bv + bw;
                if (s > 1.0) {
                    bv /= s;
                    bw /= s;
                }
                float2 uv = a.uv() * (1.0 - bv - bw) + b.uv() * bv + c.uv() * bw;
                float4 col = surface_color(m, uv, lod);
                if (masked && col.a < m.alpha_cutoff) continue;
                voxel_accumulate(g_accum, v, cell, col.rgb * diffuse,
                                 two_sided ? float3(0.0, 0.0, 0.0) : n, emission);
            }
        }
    }
}
