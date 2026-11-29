// terrain_shadow.slang — CDLOD terrain patches into a sun shadow cascade
// (R12, R27.2).
//
// The depth-only twin of terrain.slang's vertex stage: the same patch mesh,
// morph and composite height (lib/terrain_cdlod.slang), with the patches the
// selection chose for the shadow-caster volume at the camera's LOD, so the
// caster surface is the one the GBuffer drew (no acne from a mismatched
// surface). Projected with the cascade's matrix from the GPU-fitted
// CascadeData buffer (read through a buffer device address).

import csm;
import terrain_cdlod;
import terrain_cdlod_draw;
import instancing; // vertex_index(): Vulkan VertexIndex (no DrawParameters)

// Mirrors TerrainShadowPush in terrain_cdlod.cpp (48 bytes).
struct PushConstants {
    CascadeData* cascades;
    uint         cascade;
    uint         view;   // the selection view (1: shadow casters)
    float4       camera; // xyz camera world position
    uint         bucket;
    uint         pad0;
    uint         pad1;
    uint         pad2;
}
[[vk::push_constant]] PushConstants pc;

[shader("vertex")]
float4 vertex_main() : SV_Position {
    const uint id = vertex_index();
    DrawData d;
    const CdlodHeader h = d.header();
    const CdlodPatch patch = cdlod_draw_patch(pc.view, pc.bucket);
    const uint2 g = cdlod_grid_vertex(id);
    const CdlodVertex v = cdlod_vertex(d, h, patch, g.x, g.y);
    const float3 world = v.eye_relative(h) + pc.camera.xyz;
    const uint b = pc.cascade * 4;
    return pc.cascades[0].view_proj[b] * world.x + pc.cascades[0].view_proj[b + 1] * world.y +
           pc.cascades[0].view_proj[b + 2] * world.z + pc.cascades[0].view_proj[b + 3];
}

[shader("fragment")]
void fragment_main() {}
