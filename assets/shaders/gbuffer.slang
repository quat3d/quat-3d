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

// Each program is a vertex entry point and the fragment entry points that
// read the same varyings (lib/gbuffer_common.slang VsOut<X, P>): X is what
// the alpha test and the seasonal foliage read (nothing for opaque
// materials, the object-space position for MASK, plus the instance's hash
// for seasonal), P the pick pass's instance id. A vertex output no fragment
// reads is reported by the validation layer (#512), so a variant declares
// exactly what it consumes; the vertex math is shared (gbuffer_vertex).
//
//   opaque  vertex_main            masked  vertex_masked
//   seasonal vertex_seasonal       pick    vertex_pick, vertex_pick_masked, vertex_pick_seasonal
typealias OpaqueVs = VsOut<ExtraNone, NoPickSlot>;
typealias MaskedVs = VsOut<ExtraObjectPos, NoPickSlot>;
typealias SeasonalVs = VsOut<ExtraSeasonal, NoPickSlot>;
typealias OpaquePickVs = VsOut<ExtraNone, PickSlot>;
typealias MaskedPickVs = VsOut<ExtraObjectPos, PickSlot>;
typealias SeasonalPickVs = VsOut<ExtraSeasonal, PickSlot>;

[shader("vertex")]
OpaqueVs vertex_main(GBufferVsIn input) { return gbuffer_vertex<ExtraNone, NoPickSlot>(input); }

[shader("vertex")]
MaskedVs vertex_masked(GBufferVsIn input) { return gbuffer_vertex<ExtraObjectPos, NoPickSlot>(input); }

[shader("vertex")]
SeasonalVs vertex_seasonal(GBufferVsIn input) { return gbuffer_vertex<ExtraSeasonal, NoPickSlot>(input); }

[shader("vertex")]
OpaquePickVs vertex_pick(GBufferVsIn input) { return gbuffer_vertex<ExtraNone, PickSlot>(input); }

[shader("vertex")]
MaskedPickVs vertex_pick_masked(GBufferVsIn input) { return gbuffer_vertex<ExtraObjectPos, PickSlot>(input); }

[shader("vertex")]
SeasonalPickVs vertex_pick_seasonal(GBufferVsIn input) { return gbuffer_vertex<ExtraSeasonal, PickSlot>(input); }

GBufferOut gbuffer_shade<A : IAlphaMode, S : ISeasonal, F : ILodFade, X : IVsExtra>(
    VsOut<X, NoPickSlot> vs, bool front_face) {
    const GBufferVsOut input = vs.base;
    // All sampling first, then the discards, the dither last. They demote
    // (lib/demote.slang), so derivatives stay defined whatever the order;
    // the order is kept for drivers' sake and readability.
    SurfaceSample s = gbuffer_evaluate<StandardMaterial>(input);
    AlphaTestInput alpha_input;
    alpha_input.object_pos = vs.extra.object_pos();
    alpha_input.seed = pc.alpha_hash;
    A::test(s.alpha, g_material.params.alpha_cutoff, alpha_input);
    SeasonInput season = gbuffer_season_input(vs);
    S::drop(g_material.params, season);
    F::test(input);
    s.albedo *= S::look(g_material.params, season).rgb;
    return gbuffer_pack(input, s, front_face);
}

[shader("fragment")]
GBufferOut fragment_main(OpaqueVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaOpaque, NoSeason, LodSolid, ExtraNone>(input, front_face);
}

[shader("fragment")]
GBufferOut fragment_masked(MaskedVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaMasked, NoSeason, LodSolid, ExtraObjectPos>(input, front_face);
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
GBufferOut fragment_seasonal(SeasonalVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodSolid, ExtraSeasonal>(input, front_face);
}

// The crossfading instances of LOD transitions (R9.4.2), one per alpha /
// seasonal variant above.
[shader("fragment")]
GBufferOut fragment_dithered(OpaqueVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaOpaque, NoSeason, LodDithered, ExtraNone>(input, front_face);
}

[shader("fragment")]
GBufferOut fragment_masked_dithered(MaskedVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaMasked, NoSeason, LodDithered, ExtraObjectPos>(input, front_face);
}

[shader("fragment")]
GBufferOut fragment_seasonal_dithered(SeasonalVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodDithered, ExtraSeasonal>(input, front_face);
}

// The pick pass (render.pick, lib/pick.slang): the same coverage as the
// GBuffer entry points above (the material's sampling, alpha test, seasonal
// leaf drop and crossfade dither, in the same order), writing which instance
// covers the pixel and its normal instead of the surface attributes.
PickOut pick_shade<A : IAlphaMode, S : ISeasonal, F : ILodFade, X : IVsExtra>(
    VsOut<X, PickSlot> vs, bool front_face) {
    SurfaceSample s = gbuffer_evaluate<StandardMaterial>(vs.base);
    AlphaTestInput alpha_input;
    alpha_input.object_pos = vs.extra.object_pos();
    alpha_input.seed = pc.alpha_hash;
    A::test(s.alpha, g_material.params.alpha_cutoff, alpha_input);
    SeasonInput season = gbuffer_season_input(vs);
    S::drop(g_material.params, season);
    F::test(vs.base);
    return gbuffer_pick(vs, front_face);
}

[shader("fragment")]
PickOut pick_main(OpaquePickVs input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaOpaque, NoSeason, LodSolid, ExtraNone>(input, front_face);
}

[shader("fragment")]
PickOut pick_masked(MaskedPickVs input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaMasked, NoSeason, LodSolid, ExtraObjectPos>(input, front_face);
}

[shader("fragment")]
PickOut pick_seasonal(SeasonalPickVs input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodSolid, ExtraSeasonal>(input, front_face);
}

[shader("fragment")]
PickOut pick_dithered(OpaquePickVs input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaOpaque, NoSeason, LodDithered, ExtraNone>(input, front_face);
}

[shader("fragment")]
PickOut pick_masked_dithered(MaskedPickVs input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaMasked, NoSeason, LodDithered, ExtraObjectPos>(input, front_face);
}

[shader("fragment")]
PickOut pick_seasonal_dithered(SeasonalPickVs input, bool front_face : SV_IsFrontFace) {
    return pick_shade<AlphaFromMaterialFlags, SeasonalFoliage, LodDithered, ExtraSeasonal>(input, front_face);
}

// Relief (R28): the march runs first (its derivatives in uniform control
// flow), then the material at the displaced uv with the undisplaced pixel's
// gradients, then the same discards in the same order as gbuffer_shade.
GBufferReliefOut gbuffer_shade_relief<A : IAlphaMode, F : ILodFade, R : IRelief, X : IVsExtra>(
    VsOut<X, NoPickSlot> vs, bool front_face) {
    const GBufferVsOut input = vs.base;
    const GBufferRelief relief = R::march(input, front_face);
    SurfaceSample s = R::evaluate(input, relief);
    AlphaTestInput alpha_input;
    alpha_input.object_pos = vs.extra.object_pos();
    alpha_input.seed = pc.alpha_hash;
    A::test(s.alpha, g_material.params.alpha_cutoff, alpha_input);
    F::test(input);
    return gbuffer_relief_output(input, relief, gbuffer_pack(input, s, front_face));
}

[shader("fragment")]
GBufferReliefOut fragment_parallax(OpaqueVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaOpaque, LodSolid, ParallaxOcclusion, ExtraNone>(input, front_face);
}

[shader("fragment")]
GBufferReliefOut fragment_masked_parallax(MaskedVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaMasked, LodSolid, ParallaxOcclusion, ExtraObjectPos>(input, front_face);
}

[shader("fragment")]
GBufferReliefOut fragment_parallax_dithered(OpaqueVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaOpaque, LodDithered, ParallaxOcclusion, ExtraNone>(input, front_face);
}

[shader("fragment")]
GBufferReliefOut fragment_masked_parallax_dithered(MaskedVs input, bool front_face : SV_IsFrontFace) {
    return gbuffer_shade_relief<AlphaMasked, LodDithered, ParallaxOcclusion, ExtraObjectPos>(input, front_face);
}
