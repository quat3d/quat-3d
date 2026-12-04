// shadow.slang — cascaded sun shadow depth pass (Phase 7; cascades in R12).
//
// Renders scene geometry into one layer of the cascaded shadow map: depth
// only, no colour attachment, the fragment shader writes nothing. The
// cascade's view-projection comes from the CascadeData buffer (fitted on the
// GPU by csm_setup.slang, or uploaded by the CPU fallback), read through a
// buffer device address. Draws are instanced (R9.1), reading per-instance
// transforms like the GBuffer pass, through
// this cascade's visible list (GPU instance culling, R6 / R9.4). The
// casters fading out over the last metres of their caster distance (R9.4.2,
// engine/renderer/instance_cull.hpp cull_shadow_fade) are drawn with the
// dithered pair, which discards the texels the fade hides (the same
// screen-door dither as the GBuffer's LOD crossfade, in shadow texels).

import csm;
import demote;
import foliage_wind;
import instancing;

// Mirrors engine::renderer::ShadowPushConstants (56 bytes).
struct PushConstants {
    CascadeData*     cascades;
    InstanceData*    instances; // indexed through the visible list
    VisibleInstance* visible;   // this cascade's culled list, indexed by instance_index()
    uint             cascade;
    uint             frame;     // frame counter: the fade dither
    // Foliage wind (R14.2, lib/foliage_wind.slang): the casters bend as the
    // GBuffer draws them. Per draw: wind_draw (FOLIAGE_WIND_NONE: still).
    InstanceWind*    wind;
    FoliageWindDraw* wind_draws;
    uint             wind_draw;
}
[[vk::push_constant]] PushConstants pc;

struct VsIn {
    float3 position : POSITION;
}

float4 cascade_position(uint instance, float3 position) {
    const InstanceData inst = pc.instances[instance];
    float4 p = inst.world_position(position);
    if (pc.wind_draw != FOLIAGE_WIND_NONE) {
        p = float4(foliage_wind_position(pc.wind_draws[pc.wind_draw], inst.model, position,
                                         pc.wind[instance].current),
                   1.0);
    }
    uint b = pc.cascade * 4;
    return pc.cascades[0].view_proj[b] * p.x + pc.cascades[0].view_proj[b + 1] * p.y +
           pc.cascades[0].view_proj[b + 2] * p.z + pc.cascades[0].view_proj[b + 3] * p.w;
}

[shader("vertex")]
float4 vertex_main(VsIn input) : SV_Position {
    return cascade_position(pc.visible[instance_index()].index, input.position);
}

[shader("fragment")]
void fragment_main() {}

struct DitherVsOut {
    float4 clip : SV_Position;
    nointerpolation float fade : TEXCOORD0;
}

[shader("vertex")]
DitherVsOut vertex_dithered(VsIn input) {
    VisibleInstance visible = pc.visible[instance_index()];
    DitherVsOut o;
    o.clip = cascade_position(visible.index, input.position);
    o.fade = visible.fade;
    return o;
}

[shader("fragment")]
void fragment_dithered(DitherVsOut input) {
    if (!lod_dither_keep(input.fade, lod_dither_noise(floor(input.clip.xy), pc.frame))) demote_fragment();
}
