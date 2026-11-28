// gbuffer.slang — deferred GBuffer pass (Phase 3, Slice 3.5) with the built-in
// material.
//
// The pass itself (GBuffer targets, R11 velocity, instancing, glTF
// doubleSided / mirrored-instance normals) lives in lib/gbuffer_common.slang;
// this program specialises it for StandardMaterial (glTF metallic-roughness
// PBR through the bound PbrMaterial parameter block). Authored material
// shaders get the same pass from lib/material_pass_gbuffer.slang.
//
// Three fragment entry points share one body, specialised on the alpha mode
// (lib/alpha_test.slang) and the seasonal behaviour (lib/seasonal.slang):
// fragment_main for opaque materials (no discard, so the pipeline keeps early
// depth testing), fragment_masked for glTF MASK materials (discards below
// alphaCutoff; R12.11) and fragment_seasonal for seasonal foliage (R25.2:
// the alpha test, then the leaf drop and colour ramp). All write the same
// targets (alpha_variant_shader_test checks this on the SPIR-V).

import alpha_test;
import gbuffer_common;

[shader("vertex")]
GBufferVsOut vertex_main(GBufferVsIn input) {
    return gbuffer_vertex(input);
}

GBufferOut gbuffer_shade<A : IAlphaMode, S : ISeasonal>(GBufferVsOut input, bool front_face) {
    SurfaceSample s = gbuffer_evaluate<StandardMaterial>(input);
    A::test(s.alpha, g_material.params.alpha_cutoff);
    SeasonInput season = gbuffer_season_input(input);
    S::drop(g_material.params, season);
    s.albedo *= S::look(g_material.params, season).rgb;
    return gbuffer_pack(input, s, front_face);
}

[shader("fragment")]
GBufferOut fragment_main(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaOpaque, NoSeason>(input, front_face);
}

[shader("fragment")]
GBufferOut fragment_masked(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaMasked, NoSeason>(input, front_face);
}

// Seasonal foliage (MATERIAL_SEASONAL, R25.2): the alpha test, then the
// season's leaf drop and colour ramp (lib/seasonal.slang).
[shader("fragment")]
GBufferOut fragment_seasonal(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaMasked, SeasonalFoliage>(input, front_face);
}
