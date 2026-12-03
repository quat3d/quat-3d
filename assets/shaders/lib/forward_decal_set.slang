// forward_decal_set.slang — the clustered decals a forward pass applies
// (ROADMAP R24.2): descriptor set 1 of transparent_decals.slang, written by
// write_forward_decal_descriptors (engine/renderer/decal_pass.hpp) from
// DecalPass::add_cluster_cull's output.
//
// A fragment's cluster holds the decals whose box overlaps it, in draw
// order (decal_cluster_cull.slang). The decal and its texture slots differ
// between neighbouring fragments, so the texture table is indexed with
// NonUniformResourceIndex: pipelines importing this module need the
// device's shaderSampledImageArrayNonUniformIndexing (TransparentPass falls
// back to transparent.slang, without decals, when it is missing). Texture
// derivatives come from the surface (forward_decal_uv_gradients), never from
// implicit derivatives inside the divergent loop.

import decal;
import forward_decal;

// engine::renderer::decal_max_textures.
static const uint DECAL_MAX_TEXTURES = 64;
// A uv footprint wider than the whole decal samples its smallest mip anyway.
static const float MAX_FOOTPRINT = 1.0;

[[vk::binding(0, 1)]] StructuredBuffer<DecalGpu>       g_fdecals;
[[vk::binding(1, 1)]] StructuredBuffer<DecalBoundsGpu> g_fdecal_bounds;  // z: distance fade
[[vk::binding(2, 1)]] StructuredBuffer<uint2>          g_fdecal_grid;    // offset, count
[[vk::binding(3, 1)]] StructuredBuffer<uint>           g_fdecal_indices;
[[vk::binding(4, 1)]] SamplerState                     g_fdecal_sampler;
[[vk::binding(5, 1)]] Texture2D                        g_fdecal_textures[DECAL_MAX_TEXTURES];

float4 sample_slot(uint slot, float2 uv, float2 ddx_uv, float2 ddy_uv) {
    return g_fdecal_textures[NonUniformResourceIndex(slot)].SampleGrad(g_fdecal_sampler, uv,
                                                                        ddx_uv, ddy_uv);
}

public struct ClusteredForwardDecals : IForwardDecals {
    public void apply(inout ForwardDecalSurface s, uint cluster, float3 world_pos, float3 dpdx,
                      float3 dpdy, bool two_sided) {
        const uint2 range = g_fdecal_grid[cluster];
        for (uint k = 0; k < range.y; ++k) {
            const uint index = g_fdecal_indices[range.x + k];
            const DecalGpu d = g_fdecals[index];
            const float opacity = forward_decal_opacity(d, g_fdecal_bounds[index].depth.z,
                                                        world_pos, s.normal, two_sided);
            if (!(opacity > 0.0)) {
                continue;
            }
            float2 ddx_uv;
            float2 ddy_uv;
            forward_decal_uv_gradients(d, dpdx, dpdy, MAX_FOOTPRINT, ddx_uv, ddy_uv);
            const float2 uv = decal_uv(decal_local(d, world_pos));
            ForwardDecalSamples t;
            t.albedo = float4(1.0, 1.0, 1.0, 1.0);
            t.normal_ts = float3(0.0, 0.0, 1.0);
            t.orm = float4(1.0, 1.0, 1.0, 1.0);
            if (d.textures.x != DECAL_NO_TEXTURE) {
                t.albedo = sample_slot(d.textures.x, uv, ddx_uv, ddy_uv);
            }
            if ((d.textures.w & DECAL_NORMAL) != 0u && d.textures.y != DECAL_NO_TEXTURE) {
                // Z rebuilt from XY, as lib/material.slang reads normal maps.
                float2 nxy = sample_slot(d.textures.y, uv, ddx_uv, ddy_uv).xy * 2.0 - 1.0;
                nxy *= d.surface.z;
                const float nz = sqrt(saturate(1.0 - dot(nxy, nxy)));
                t.normal_ts = normalize(float3(nxy, max(nz, 1e-3)));
            }
            if (d.textures.z != DECAL_NO_TEXTURE) {
                t.orm = sample_slot(d.textures.z, uv, ddx_uv, ddy_uv);
            }
            forward_decal_apply(s, d, opacity, t, two_sided);
        }
    }
}
