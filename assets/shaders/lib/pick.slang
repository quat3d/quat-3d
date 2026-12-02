// pick.slang — the entity-pick targets (render.pick, ROADMAP A14.1, #333).
//
// The pick pass redraws the frame's opaque geometry into a small region (the
// pixel or rectangle being picked) through an off-centre projection, with
// the same programs, instances, levels of detail and alpha tests as the
// GBuffer, so what it reports is what the user sees. It writes which surface
// covers each pixel (an id) and that surface's world normal; the depth
// target gives the point (engine/renderer/pick.hpp decodes the readback).

// What covers the pixel: 0 nothing, 1.. an instance of the frame's
// instanced draw list (its index + 1), or one of the reserved ids below.
public static const uint k_pick_none = 0u;
public static const uint k_pick_terrain = 0xFFFFFFFEu;

public struct PickOut {
    public uint   id     : SV_Target0;
    public float4 normal : SV_Target1; // xyz world-space surface normal toward the viewer side
}
