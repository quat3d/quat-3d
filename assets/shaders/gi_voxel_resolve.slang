// gi_voxel_resolve.slang — turns the tier-0 GI voxel scene's accumulation
// records (gi_voxelize*.slang) into the volumes the probe tracer reads
// (R15.1): mean albedo with occupancy, mean normal with its coherence, mean
// emission, and the surface's plane point or box; then clears each record
// for the next voxelisation. Only
// the voxels the voxelisation rebuilt are resolved, one dispatch per clip
// box, each writing the voxels its box owns (voxel_clip_owner: a voxel in
// two boxes is resolved once, as its record is cleared here); voxels
// outside every box keep their values.

import gi_voxels;

ConstantBuffer<VoxelCascadeConstants>   g_voxels;

// Mirrors ResolvePush in voxel_scene.cpp.
struct ResolvePush {
    uint level; // the voxel cascade level to resolve
    uint clip;  // the clip box this dispatch covers
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] ResolvePush pc;
RWByteAddressBuffer                     g_accum;
[format("rgba8")] RWTexture3D<float4>   g_albedo;   // rgb albedo, a solid
[format("rgba8")] RWTexture3D<float4>   g_normals;  // rgb voxel_normal_encode, a coherence
[format("rgba16f")] RWTexture3D<float4> g_emission; // rgb emitted radiance
// xyz the mean surface point in the voxel (0..1) or its surface box, a which.
[format("rgba8")] RWTexture3D<float4>   g_positions;

[shader("compute")]
[numthreads(4, 4, 4)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    VoxelSceneConstants v = g_voxels.levels[pc.level];
    int3 p = v.clip_lo[pc.clip].xyz + int3(tid);
    if (any(p > v.clip_hi[pc.clip].xyz) || !voxel_inside(v, p)) return;
    if (voxel_clip_owner(v, p) != int(pc.clip)) return; // an earlier box resolves it
    uint at = voxel_linear(v, p) * VOXEL_ACCUM_STRIDE * 4;
    int3 texel = voxel_texel(v, p);
    uint4 a = g_accum.Load4(at);
    uint4 nb = g_accum.Load4(at + 16); // normal xyz, emission r
    uint2 e = g_accum.Load2(at + 32);  // emission g, b
    uint3 q = g_accum.Load3(at + 40);  // surface position sums
    uint2 slices = g_accum.Load2(at + 52); // slice masks: x | y << 16, z
    g_accum.Store4(at, uint4(0, 0, 0, 0));
    g_accum.Store4(at + 16, uint4(0, 0, 0, 0));
    g_accum.Store2(at + 32, uint2(0, 0));
    g_accum.Store3(at + 40, uint3(0, 0, 0));
    g_accum.Store2(at + 52, uint2(0, 0));
    if (a.w == 0) {
        g_albedo[texel] = float4(0.0, 0.0, 0.0, 0.0);
        g_normals[texel] = float4(voxel_normal_encode(float3(0.0, 0.0, 0.0)), 0.0);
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
    g_normals[texel] = float4(voxel_normal_encode(n * coherence), coherence);
    g_emission[texel] = float4(emission, 0.0);
    // Surfaces that agree are a plane through their mean point; others are
    // the box of the slices they reach (lib/gi_voxels.slang, VoxelBox).
    if (coherence > VOXEL_PLANE_COHERENCE) {
        g_positions[texel] =
            float4(saturate(float3(q) / (VOXEL_POSITION_SCALE * count)), VOXEL_HOLDS_PLANE);
    } else {
        uint3 mask = uint3(slices.x & 0xffffu, slices.x >> 16, slices.y & 0xffffu);
        // Every sample sets a slice per axis; never empty for a solid voxel.
        mask = max(mask, uint3(1u, 1u, 1u));
        g_positions[texel] = voxel_box_pack(firstbitlow(mask), firstbithigh(mask));
    }
}
