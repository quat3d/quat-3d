// demote.slang — discarding a fragment without ending its invocation.
//
// Slang lowers `discard` to OpKill: the invocation stops, so in a quad with
// a discarded fragment every derivative taken afterwards (implicit-LOD
// texture sampling, ddx / ddy / fwidth, the GBuffer's specular AA) is
// undefined in the quad's surviving fragments. Shaders that combine
// discards — the alpha test, the seasonal leaf drop and the LOD / caster-
// distance dither (R9.4.2) — then sample garbage mips or cut the wrong
// texels next to a dithered-out neighbour.
//
// OpDemoteToHelperInvocation (SPV_EXT_demote_to_helper_invocation, core in
// SPIR-V 1.6; the shaderDemoteToHelperInvocation feature is core and
// required in Vulkan 1.3, enabled in src/rhi/device.cpp) instead turns the
// invocation into a helper: its outputs and side effects are dropped, but it
// keeps running for its quad's derivatives. Every engine shader discards
// through demote_fragment(); tests/rhi/spirv_capability_test.cpp checks that
// no cooked shader contains OpKill.
//
// Reference: Vulkan 1.3 specification, "Helper Invocations" and
// "OpDemoteToHelperInvocation"; SPV_EXT_demote_to_helper_invocation.

// Discards this fragment: nothing it writes after this point reaches a
// target or memory, but it stays alive as a helper invocation.
[require(fragment)]
public void demote_fragment() {
    spirv_asm {
        OpCapability DemoteToHelperInvocation;
        OpExtension "SPV_EXT_demote_to_helper_invocation";
        OpDemoteToHelperInvocation
    };
}
