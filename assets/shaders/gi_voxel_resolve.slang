// gi_voxel_resolve.slang — turns the tier-0 GI voxel scene's accumulation
// records (gi_voxelize*.slang) into the volumes the probe tracer reads
// (R15.1): mean albedo with occupancy, mean normal with its coherence, mean
// emission, mean surface point and the direction bins' planes; then clears
// each record for the next voxelisation. Only
// the region the voxelisation rebuilt (clip_lo .. clip_hi) is resolved;
// voxels outside it keep their values.

import gi_voxels;

ConstantBuffer<VoxelCascadeConstants>   g_voxels;

// Mirrors ResolvePush in voxel_scene.cpp.
struct ResolvePush {
    uint level; // the voxel cascade level to resolve
    uint pad0;
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] ResolvePush pc;
RWByteAddressBuffer                     g_accum;
[format("rgba8")] RWTexture3D<float4>   g_albedo;   // rgb albedo, a solid
[format("rgba8")] RWTexture3D<float4>   g_normals;  // rgb normal * 0.5 + 0.5, a coherence
[format("rgba16f")] RWTexture3D<float4> g_emission; // rgb emitted radiance
[format("rgba8")] RWTexture3D<float4>   g_positions; // xyz mean surface point in the voxel (0..1)
[format("rgba8")] RWTexture3D<float4>   g_planes;    // direction bins' planes (voxel_planes_texel)

[shader("compute")]
[numthreads(4, 4, 4)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    VoxelSceneConstants v = g_voxels.levels[pc.level];
    int3 p = v.clip_lo.xyz + int3(tid);
    if (any(p > v.clip_hi.xyz) || !voxel_inside(v, p)) return;
    uint at = voxel_linear(v, p) * VOXEL_ACCUM_STRIDE * 4;
    int3 texel = voxel_texel(v, p);
    uint4 a = g_accum.Load4(at);
    uint4 nb = g_accum.Load4(at + 16); // normal xyz, emission r
    uint2 e = g_accum.Load2(at + 32);  // emission g, b
    uint3 q = g_accum.Load3(at + 40);  // surface position sums
    // Direction bins: count and position sum per bin (+x -x +y -y +z -z).
    uint bins_at = at + VOXEL_ACCUM_BINS * 4;
    uint4 b0 = g_accum.Load4(bins_at);
    uint4 b1 = g_accum.Load4(bins_at + 16);
    uint4 b2 = g_accum.Load4(bins_at + 32);
    g_accum.Store4(at, uint4(0, 0, 0, 0));
    g_accum.Store4(at + 16, uint4(0, 0, 0, 0));
    g_accum.Store2(at + 32, uint2(0, 0));
    g_accum.Store3(at + 40, uint3(0, 0, 0));
    g_accum.Store4(bins_at, uint4(0, 0, 0, 0));
    g_accum.Store4(bins_at + 16, uint4(0, 0, 0, 0));
    g_accum.Store4(bins_at + 32, uint4(0, 0, 0, 0));
    int3 pt0 = voxel_planes_texel(v, p, 0);
    int3 pt1 = voxel_planes_texel(v, p, 1);
    if (a.w == 0) {
        g_planes[pt0] = float4(0.0, 0.0, 0.0, 0.0);
        g_planes[pt1] = float4(0.0, 0.0, 0.0, 0.0);
        g_albedo[texel] = float4(0.0, 0.0, 0.0, 0.0);
        g_normals[texel] = float4(0.5, 0.5, 0.5, 0.0);
        g_emission[texel] = float4(0.0, 0.0, 0.0, 0.0);
        g_positions[texel] = float4(0.5, 0.5, 0.5, 0.0);
        return;
    }
    float count = float(a.w);
    float3 albedo = float3(a.xyz) / (VOXEL_ALBEDO_SCALE * count);
    float3 nsum = float3(int3(asint(nb.x), asint(nb.y), asint(nb.z))) / (VOXEL_NORMAL_SCALE * count);
    float coherence = saturate(length(nsum));
    float3 n = coherence > 1e-3 ? nsum / length(nsum) : float3(0.0, 0.0, 0.0);
    // Surfaces facing opposite ways (both sides of a thin wall) average to a
    // short normal: stored short, the tracer falls back to the entry face.
    float3 emission = float3(float(nb.w), float(e.x), float(e.y)) / (VOXEL_EMISSION_SCALE * count);
    g_albedo[texel] = float4(saturate(albedo), 1.0);
    g_normals[texel] = float4(n * coherence * 0.5 + 0.5, coherence);
    g_emission[texel] = float4(emission, 0.0);
    g_positions[texel] = float4(saturate(float3(q) / (VOXEL_POSITION_SCALE * count)), 1.0);
    float o[6];
    uint2 bins[6] = { b0.xy, b0.zw, b1.xy, b1.zw, b2.xy, b2.zw };
    for (int b = 0; b < 6; ++b) {
        o[b] = bins[b].x == 0 ? -1.0 : float(bins[b].y) / (VOXEL_POSITION_SCALE * float(bins[b].x));
    }
    g_planes[pt0] = voxel_planes_encode(o[0], o[1], o[2], o[3]);
    g_planes[pt1] = voxel_planes_encode(o[4], o[5], -1.0, -1.0);
}
