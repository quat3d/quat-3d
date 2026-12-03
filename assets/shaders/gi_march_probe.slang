// gi_march_probe.slang — marches rays through the tier-0 GI voxel scene with
// lib/gi_voxels.slang's voxel_march, so GpuGiThinSlab can check what the
// probes' tracer finds against known geometry (#504). A test kernel, as
// gi_media_probe.slang is.
//
// Input 2 i: xyz origin, w t_max (m). Input 2 i + 1: xyz unit direction.
// Output i: x hit distance (m), y 1 when it hit, z 1 when a back face.

import gi_voxels;

struct MarchPush {
    uint count;
    uint pad0;
    uint pad1;
    uint pad2;
}
[[vk::push_constant]] MarchPush pc;

ConstantBuffer<VoxelCascadeConstants> g_voxels;
Texture3D<float4>                     g_vox_albedo;
Texture3D<float4>                     g_vox_normals;
Texture3D<float4>                     g_vox_positions;
StructuredBuffer<float4>              g_rays;
RWStructuredBuffer<float4>            g_out;

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.count) return;
    float4 o = g_rays[id.x * 2];
    float3 d = g_rays[id.x * 2 + 1].xyz;
    VoxelHit h = voxel_march(g_voxels.levels[0], g_vox_albedo, g_vox_normals, g_vox_positions,
                             o.xyz, d, o.w);
    g_out[id.x] = float4(h.t, h.hit ? 1.0 : 0.0, h.backface ? 1.0 : 0.0, 0.0);
}
