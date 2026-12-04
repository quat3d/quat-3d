// transparent.slang — the forward transparent pass without decals (Phase 7;
// the shading is lib/transparent_shading.slang). TransparentPass uses it on
// devices without shaderSampledImageArrayNonUniformIndexing, which the
// decal variant (transparent_decals.slang, R24.2) needs.

import transparent_shading;
import forward_decal;

[shader("vertex")]
VsOut vertex_main(VsIn input) {
    return transparent_vertex(input);
}

[shader("fragment")]
float4 fragment_main(VsOut input) : SV_Target0 {
    return transparent_fragment(input, NoForwardDecals());
}
