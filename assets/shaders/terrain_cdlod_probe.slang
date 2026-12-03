// terrain_cdlod_probe.slang — evaluates the shared CDLOD vertex function
// (lib/terrain_cdlod.slang cdlod_vertex: morph, composite height, planetary
// curvature) for every grid vertex of the patches a view selected, so a
// test can compare the GPU vertex with the CPU reference
// (engine/terrain/cdlod.hpp) and check that edges shared by neighbouring
// patches coincide (R27.2). Reads the same CDLOD ParameterBlock the draw
// pipelines bind (lib/terrain_cdlod_draw.slang).
//
// Thread i: patch i / 289 of the view (the selection's patch order), grid
// vertex i % 289 (cdlod_grid_vertex). Output: lattice relative to the frame
// origin, curved height, morph factor.

import terrain_cdlod;
import terrain_cdlod_draw;

RWStructuredBuffer<float4> g_probe_out;

// Mirrors ProbePush in tests/render/terrain_cdlod_vertex_gpu_test.cpp.
struct PushConstants {
    uint view;
    uint patches; // patches to evaluate (from the view's start)
    uint pad0;
    uint pad1;
}
[[vk::push_constant]] PushConstants pc;

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid: SV_DispatchThreadID) {
    const uint n = (CDLOD_PATCH_QUADS + 1) * (CDLOD_PATCH_QUADS + 1);
    const uint i = tid.x;
    if (i >= pc.patches * n) return;
    DrawData d;
    const CdlodHeader h = d.header();
    const CdlodPatch patch = g_cdlod.patches[pc.view * CDLOD_PATCH_CAPACITY + i / n];
    const uint2 g = cdlod_grid_vertex(i % n);
    const CdlodVertex v = cdlod_vertex(d, h, patch, g.x, g.y);
    g_probe_out[i] = float4(v.lattice, v.height, v.morph);
}
