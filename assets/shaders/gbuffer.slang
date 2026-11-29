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
// the material's own alpha mode, then the leaf drop and colour ramp). All write the same
// targets (alpha_variant_shader_test checks this on the SPIR-V).

import alpha_test;
import gbuffer_common;

[shader("vertex")]
GBufferVsOut vertex_main(GBufferVsIn input) {
    return gbuffer_vertex(input);
}

GBufferOut gbuffer_shade<A : IAlphaMode, S : ISeasonal>(GBufferVsOut input, bool front_face) {
    SurfaceSample s = gbuffer_evaluate<StandardMaterial>(input);
    AlphaTestInput alpha_input;
    alpha_input.object_pos = input.object_pos;
    alpha_input.seed = pc.alpha_hash;
    A::test(s.alpha, g_material.params.alpha_cutoff, alpha_input);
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

// Seasonal materials keep their glTF alpha mode inside one pipeline: MASK
// cuts out below alphaCutoff, OPAQUE ignores alpha. The flag is uniform per
// draw, and the shadow casters' fragment_seasonal makes the same test, so a
// seasonal surface has the same coverage in both passes.
struct AlphaFromMaterialFlags : IAlphaMode {
    static void test(float alpha, float cutoff, AlphaTestInput input) {
        if ((g_material.params.flags & MATERIAL_ALPHA_MASK) != 0) {
            AlphaMasked::test(alpha, cutoff, input); // hashed when the pass hashes
        }
    }
}

// Seasonal foliage (MATERIAL_SEASONAL, R25.2): the material's alpha test,
// then the season's leaf drop and colour ramp (lib/seasonal.slang).
[shader("fragment")]
GBufferOut fragment_seasonal(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaFromMaterialFlags, SeasonalFoliage>(input, front_face);
}
