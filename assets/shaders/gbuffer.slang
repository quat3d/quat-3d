// gbuffer.slang — deferred GBuffer pass (Phase 3, Slice 3.5) with the built-in
// material.
//
// The pass itself (GBuffer targets, R11 velocity, instancing, glTF
// doubleSided / mirrored-instance normals) lives in lib/gbuffer_common.slang;
// this program specialises it for StandardMaterial (glTF metallic-roughness
// PBR through the bound PbrMaterial parameter block). Authored material
// shaders get the same pass from lib/material_pass_gbuffer.slang.
//
// The fragment entry points share one body, specialised on three
// independent discards, composed after all of the material's sampling, in a
// fixed order with the dither last (any of them discarding hides the
// fragment; each demotes, lib/demote.slang, so the quad's derivatives stay
// defined; the shadow casters' shadow_material.slang composes the same
// three, so coverage matches in both passes):
//   * the alpha mode (lib/alpha_test.slang): fragment_main for opaque
//     materials (no discard, so the pipeline keeps early depth testing),
//     fragment_masked for glTF MASK materials (discards below alphaCutoff;
//     R12.11);
//   * the seasonal behaviour (lib/seasonal.slang): fragment_seasonal for
//     seasonal foliage (R25.2: the material's own alpha mode, then the leaf
//     drop and colour ramp);
//   * the LOD crossfade (lib/gbuffer_common.slang ILodFade, R9.4.2): the
//     *_dithered twins draw the instances blending between two levels.
//   * the relief (lib/gbuffer_common.slang IRelief, R28): the *_parallax
//     twins of the opaque and alpha-tested entry points march the material's
//     height map (parallax occlusion) before the material is read, and also
//     write the displaced depth (conservative, SV_DepthGreaterEqual), its
//     velocity and the relief's self-shadow. Seasonal materials draw flat.
// All write the same targets (alpha_variant_shader_test checks this on the
// SPIR-V).

import alpha_test;
import gbuffer_common;

[shader("vertex")]
GBufferVsOut vertex_main(GBufferVsIn input) {
    return gbuffer_vertex(input);
}

GBufferOut gbuffer_shade<A : IAlphaMode, S : ISeasonal, F : ILodFade>(GBufferVsOut input,
                                                                      bool front_face) {
    // All sampling first, then the discards, the dither last. They demote
    // (lib/demote.slang), so derivatives stay defined whatever the order;
    // the order is kept for drivers' sake and readability.
    SurfaceSample s = gbuffer_evaluate<StandardMaterial>(input);
    AlphaTestInput alpha_input;
    alpha_input.object_pos = input.object_pos;
    alpha_input.seed = pc.alpha_hash;
    A::test(s.alpha, g_material.params.alpha_cutoff, alpha_input);
    SeasonInput season = gbuffer_season_input(input);
    S::drop(g_material.params, season);
    F::test(input);
    s.albedo *= S::look(g_material.params, season).rgb;
    return gbuffer_pack(input, s, front_face);
}

[shader("fragment")]
GBufferOut fragment_main(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaOpaque, NoSeason, LodSolid>(input, front_face);
}

[shader("fragment")]
GBufferOut fragment_masked(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaMasked, NoSeason, LodSolid>(input, front_face);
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
    return gbuffer_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodSolid>(input, front_face);
}

// The crossfading instances of LOD transitions (R9.4.2), one per alpha /
// seasonal variant above.
[shader("fragment")]
GBufferOut fragment_dithered(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaOpaque, NoSeason, LodDithered>(input, front_face);
}

[shader("fragment")]
GBufferOut fragment_masked_dithered(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaMasked, NoSeason, LodDithered>(input, front_face);
}

[shader("fragment")]
GBufferOut fragment_seasonal_dithered(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodDithered>(input,
                                                                                front_face);
}

// The pick pass (render.pick, lib/pick.slang): the same coverage as the
// GBuffer entry points above (the material's sampling, alpha test, seasonal
// leaf drop and crossfade dither, in the same order), writing which instance
// covers the pixel and its normal instead of the surface attributes.
PickOut pick_shade<A : IAlphaMode, S : ISeasonal, F : ILodFade>(GBufferVsOut input,
                                                                bool front_face) {
    SurfaceSample s = gbuffer_evaluate<StandardMaterial>(input);
    AlphaTestInput alpha_input;
    alpha_input.object_pos = input.object_pos;
    alpha_input.seed = pc.alpha_hash;
    A::test(s.alpha, g_material.params.alpha_cutoff, alpha_input);
    SeasonInput season = gbuffer_season_input(input);
    S::drop(g_material.params, season);
    F::test(input);
    return gbuffer_pick(input, front_face);
}

[shader("fragment")]
PickOut pick_main(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaOpaque, NoSeason, LodSolid>(input, front_face);
}

[shader("fragment")]
PickOut pick_masked(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaMasked, NoSeason, LodSolid>(input, front_face);
}

[shader("fragment")]
PickOut pick_seasonal(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodSolid>(input, front_face);
}

[shader("fragment")]
PickOut pick_dithered(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaOpaque, NoSeason, LodDithered>(input, front_face);
}

[shader("fragment")]
PickOut pick_masked_dithered(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaMasked, NoSeason, LodDithered>(input, front_face);
}

[shader("fragment")]
PickOut pick_seasonal_dithered(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodDithered>(input, front_face);
}

// Relief (R28): the march runs first (its derivatives in uniform control
// flow), then the material at the displaced uv with the undisplaced pixel's
// gradients, then the same discards in the same order as gbuffer_shade.
GBufferReliefOut gbuffer_shade_relief<A : IAlphaMode, F : ILodFade, R : IRelief>(
    GBufferVsOut input, bool front_face) {
    const GBufferRelief relief = R::march(input, front_face);
    SurfaceSample s = R::evaluate(input, relief);
    AlphaTestInput alpha_input;
    alpha_input.object_pos = input.object_pos;
    alpha_input.seed = pc.alpha_hash;
    A::test(s.alpha, g_material.params.alpha_cutoff, alpha_input);
    F::test(input);
    return gbuffer_relief_output(input, relief, gbuffer_pack(input, s, front_face));
}

[shader("fragment")]
GBufferReliefOut fragment_parallax(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaOpaque, LodSolid, ParallaxOcclusion>(input, front_face);
}

[shader("fragment")]
GBufferReliefOut fragment_masked_parallax(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaMasked, LodSolid, ParallaxOcclusion>(input, front_face);
}

[shader("fragment")]
GBufferReliefOut fragment_parallax_dithered(GBufferVsOut input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaOpaque, LodDithered, ParallaxOcclusion>(input, front_face);
}

[shader("fragment")]
GBufferReliefOut fragment_masked_parallax_dithered(GBufferVsOut input,
                                                   bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaMasked, LodDithered, ParallaxOcclusion>(input, front_face);
}
