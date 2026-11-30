// gi_voxel_resolve.slang — turns the tier-0 GI voxel scene's accumulation
// records (gi_voxelize*.slang) into the volumes the probe tracer reads
// (R15.1): mean albedo with occupancy, mean normal with its coherence, and
// mean emission; then clears each record for the next voxelisation. Only
// the region the voxelisation rebuilt (clip_lo .. clip_hi) is resolved;
// voxels outside it keep their values.

import gi_voxels;

ConstantBuffer<VoxelSceneConstants>     g_voxels;
RWByteAddressBuffer                     g_accum;
[format("rgba8")] RWTexture3D<float4>   g_albedo;   // rgb albedo, a solid
[format("rgba8")] RWTexture3D<float4>   g_normals;  // rgb normal * 0.5 + 0.5, a coherence
[format("rgba16f")] RWTexture3D<float4> g_emission; // rgb emitted radiance

[shader("compute")]
[numthreads(4, 4, 4)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    VoxelSceneConstants v = g_voxels;
    int3 p = v.clip_lo.xyz + int3(tid);
    if (any(p > v.clip_hi.xyz) || !voxel_inside(v, p)) return;
    uint at = voxel_linear(v, p) * VOXEL_ACCUM_STRIDE * 4;
    uint4 a = g_accum.Load4(at);
    uint4 nb = g_accum.Load4(at + 16); // normal xyz, emission r
    uint2 e = g_accum.Load2(at + 32);  // emission g, b
    g_accum.Store4(at, uint4(0, 0, 0, 0));
    g_accum.Store4(at + 16, uint4(0, 0, 0, 0));
    g_accum.Store2(at + 32, uint2(0, 0));
    if (a.w == 0) {
        g_albedo[p] = float4(0.0, 0.0, 0.0, 0.0);
        g_normals[p] = float4(0.5, 0.5, 0.5, 0.0);
        g_emission[p] = float4(0.0, 0.0, 0.0, 0.0);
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
    g_albedo[p] = float4(saturate(albedo), 1.0);
    g_normals[p] = float4(n * coherence * 0.5 + 0.5, coherence);
    g_emission[p] = float4(emission, 0.0);
}
