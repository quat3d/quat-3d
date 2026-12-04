// transparent_decals.slang — the forward transparent pass with the decals
// binned into the light clusters (ROADMAP R24.2; the shading is
// lib/transparent_shading.slang, the decals' set 1 lib/forward_decal_set.slang).
// Needs shaderSampledImageArrayNonUniformIndexing; TransparentPass falls back
// to transparent.slang without it.

import transparent_shading;
import forward_decal;
import forward_decal_set;

[shader("vertex")]
VsOut vertex_main(VsIn input) {
    return transparent_vertex(input);
}

[shader("fragment")]
float4 fragment_main(VsOut input) : SV_Target0 {
    return transparent_fragment(input, ClusteredForwardDecals());
}
