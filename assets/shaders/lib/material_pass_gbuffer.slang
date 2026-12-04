// material_pass_gbuffer.slang — the GBuffer pass for an authored material
// shader (ROADMAP A6).
//
// A library module with entry points and one unresolved type: SurfaceMaterial.
// A material shader (assets/shaders/materials/<name>.slang) supplies it with
//     export struct SurfaceMaterial : IMaterial = <its struct>;
// and is linked against this module's cooked .slang-module in one slangc run
// (cmake/CompileShaders.cmake, rhi::ShaderCompiler), which yields
// cooked/shaders/materials/<name>.gbuffer.spv. Link-time specialisation: the
// material is resolved and inlined when the program is linked, so the result
// is the same code a hand-specialised pass would be, and the pipeline layout
// is exactly the built-in pass's (lib/gbuffer_common.slang).

import gbuffer_common;
import demote;

extern struct SurfaceMaterial : IMaterial;

// Authored materials read no optional varying: the alpha cut-out is a plain
// 0.5 test, and there is no seasonal behaviour.
typealias GBufferVs = VsOut<ExtraNone, NoPickSlot>;
typealias PickVs = VsOut<ExtraNone, PickSlot>;

[shader("vertex")]
GBufferVs vertex_main(GBufferVsIn input) {
    return gbuffer_vertex<ExtraNone, NoPickSlot>(input);
}

// The pick pass's vertex stage: the same math, plus the instance's id.
[shader("vertex")]
PickVs vertex_pick(GBufferVsIn input) {
    return gbuffer_vertex<ExtraNone, PickSlot>(input);
}

// Authored materials may cut holes: alpha below 0.5 discards the fragment.
[shader("fragment")]
GBufferOut fragment_main(GBufferVs vs, bool front_face : SV_IsFrontFace) {
    const GBufferVsOut input = vs.base;
    SurfaceSample s = gbuffer_evaluate<SurfaceMaterial>(input);
    if (s.alpha < 0.5) demote_fragment();
    // Authored programs discard anyway: one pipeline serves the solid and
    // the crossfading (R9.4.2) draws. The dither comes after the material's
    // sampling (lib/demote.slang keeps the quad's derivatives defined either
    // way).
    LodDithered::test(input);
    return gbuffer_pack(input, s, front_face);
}

// The pick pass (render.pick, lib/pick.slang): the same coverage as
// fragment_main (the material's own cut-out, then the crossfade dither).
[shader("fragment")]
PickOut pick_main(PickVs vs, bool front_face : SV_IsFrontFace) {
    SurfaceSample s = gbuffer_evaluate<SurfaceMaterial>(vs.base);
    if (s.alpha < 0.5) demote_fragment();
    LodDithered::test(vs.base);
    return gbuffer_pick(vs, front_face);
}
