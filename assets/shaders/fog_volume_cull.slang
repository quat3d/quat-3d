// fog_volume_cull.slang — bins the frame's local fog volumes into R10.1's
// clustered grid (ROADMAP R13.3; #212), so each froxel of fog_scatter.slang
// tests only the volumes whose bounding sphere overlaps its cluster instead
// of every volume in view. The same culling as light_cull.slang (one thread
// per cluster, the volume list streamed through shared memory in batches,
// count first, reserve exactly that many slots with one atomic, then write
// in ascending volume order), against each volume's world-space bounding
// sphere (FogVolumeGpu.bounds) moved to view space.
//
// Output: g_grid[cluster] = (offset, count) into g_indices. g_counter[0]
// must be zero before the dispatch. A cluster whose list does not fit the
// capacity left after its reservation gets (0, FOG_BINS_OVERFLOW) instead,
// and fog_scatter tests every volume for it: always correct, only slower in
// that frame. Truncating the list (as the light cull does) would drop
// volumes from whichever clusters reserved last, an order that changes
// every frame, so the fog would flicker in cluster-sized blocks (#318's
// review). g_counter[0] still holds the requested total.

import clustered_lights;
import fog;

static const uint CULL_GROUP_SIZE = 64;

struct FogCullPush {
    uint volume_count;
    uint capacity; // entries of g_indices
    uint pad0;
    uint pad1;
}
[[vk::push_constant]] FogCullPush pc;

ConstantBuffer<ClusterParams>  g_params;
StructuredBuffer<FogVolumeGpu> g_volumes;
RWStructuredBuffer<uint2>      g_grid;
RWStructuredBuffer<uint>       g_indices;
RWStructuredBuffer<uint>       g_counter;

groupshared float4 s_spheres[CULL_GROUP_SIZE]; // view-space centre, radius

void load_batch(ClusterParams p, uint base, uint local) {
    uint vi = base + local;
    float4 sphere = float4(0.0, 0.0, 0.0, 0.0); // radius 0 = touches nothing
    if (vi < pc.volume_count) {
        float4 b = g_volumes[vi].bounds;
        sphere = float4(cluster_mul(p.view, float4(b.xyz, 1.0)).xyz, b.w);
    }
    s_spheres[local] = sphere;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID, uint local : SV_GroupIndex) {
    ClusterParams p = g_params;
    uint cluster_total = p.dims.x * p.dims.y * p.dims.z;
    uint cluster = tid.x;
    bool active = cluster < cluster_total;

    float3 box_min = float3(0.0, 0.0, 0.0);
    float3 box_max = float3(0.0, 0.0, 0.0);
    if (active) {
        uint3 c = uint3(cluster % p.dims.x, (cluster / p.dims.x) % p.dims.y,
                        cluster / (p.dims.x * p.dims.y));
        cluster_aabb(p, c, box_min, box_max);
    }

    uint count = 0;
    for (uint base = 0; base < pc.volume_count; base += CULL_GROUP_SIZE) {
        load_batch(p, base, local);
        GroupMemoryBarrierWithGroupSync();
        uint n = min(CULL_GROUP_SIZE, pc.volume_count - base);
        if (active) {
            for (uint j = 0; j < n; ++j) {
                float4 s = s_spheres[j];
                if (cluster_sphere_overlaps(box_min, box_max, s.xyz, s.w)) ++count;
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }

    uint offset = 0;
    if (active && count > 0) InterlockedAdd(g_counter[0], count, offset);
    bool fits = offset <= pc.capacity && count <= pc.capacity - offset;
    uint stored = fits ? count : 0;

    uint written = 0;
    for (uint base = 0; base < pc.volume_count; base += CULL_GROUP_SIZE) {
        load_batch(p, base, local);
        GroupMemoryBarrierWithGroupSync();
        uint n = min(CULL_GROUP_SIZE, pc.volume_count - base);
        for (uint j = 0; j < n && written < stored; ++j) {
            float4 s = s_spheres[j];
            if (cluster_sphere_overlaps(box_min, box_max, s.xyz, s.w)) {
                g_indices[offset + written] = base + j;
                ++written;
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (active) g_grid[cluster] = fits ? uint2(offset, count) : uint2(0, FOG_BINS_OVERFLOW);
}
